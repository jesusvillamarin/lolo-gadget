/* Wi-Fi: recuerda hasta 5 redes y usa la primera que encuentre, en el orden en que se agregaron.
 * Para agregar una abre una red temporal con una pagina. */
#include "red.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "servidor_local.h"      /* PRUEBA_REDES, solo al probar */

static const char *TAG = "red";
static volatile red_estado_t s_estado = RED_CONECTANDO;
static volatile bool s_error, s_portal, s_probando;
static int s_fallos;
static char s_ap[16], s_clave[12], s_qr[64];
static wifi_config_t s_nueva;
static httpd_handle_t s_web;
static esp_timer_handle_t s_cierre, s_reintento, s_reinicio;

red_estado_t red_estado(void) { return s_estado; }
const char *red_ap_nombre(void) { return s_ap; }
const char *red_ap_clave(void) { return s_clave; }
const char *red_ap_qr(void) { return s_qr; }
bool red_hubo_error(void) { bool e = s_error; s_error = false; return e; }

#define REDES 5
#define DEBIL (-85)
typedef struct { char ssid[33], clave[65]; } conocida_t;
static conocida_t s_red[REDES];
static int s_n, s_cual;                      /* cuantas hay y cual se usa */
static uint32_t s_malas;                     /* las que ya fallaron en esta ronda */
static bool s_solo;                          /* olvidar las demas al guardar la nueva */
static int s_mismo;                          /* fallos seguidos con la misma red */
static httpd_handle_t s_web2;                /* pagina abierta en la red de siempre */
static volatile int s_pagina;                /* 0 cerrada, 1 abierta, 2 ya guardo */
static char s_ruta[12], s_url[40];

static void escribir(void)
{
#if defined PRUEBA_REDES || defined PRUEBA_PAGINA
    ESP_LOGW(TAG, "prueba: se guardarian %d redes", s_n); return;
#endif
    nvs_handle_t h;
    if (nvs_open("red", NVS_READWRITE, &h) != ESP_OK) return;
    esp_err_t e = nvs_set_blob(h, "lista", s_red, sizeof s_red);
    if (e == ESP_OK) e = nvs_commit(h);
    if (e == ESP_OK) { nvs_erase_key(h, "ssid"); nvs_erase_key(h, "clave"); nvs_commit(h); }      /* formato anterior: una sola red */
    else ESP_LOGE(TAG, "no pude guardar las redes: %s", esp_err_to_name(e));
    nvs_close(h);
}
static void leer(void)
{
    nvs_handle_t h; size_t t = sizeof s_red, a = 32, b = 64;
    if (nvs_open("red", NVS_READONLY, &h) != ESP_OK) return;
    bool vieja = false;
    if (nvs_get_blob(h, "lista", s_red, &t) != ESP_OK || t != sizeof s_red) {
        memset(s_red, 0, sizeof s_red);
        vieja = nvs_get_blob(h, "ssid", s_red[0].ssid, &a) == ESP_OK && nvs_get_blob(h, "clave", s_red[0].clave, &b) == ESP_OK;
        if (!vieja) memset(s_red, 0, sizeof s_red);
    }
    nvs_close(h);
    for (s_n = 0; s_n < REDES && s_red[s_n].ssid[0]; s_n++) s_red[s_n].ssid[32] = s_red[s_n].clave[64] = 0;
    if (vieja && s_n) escribir();
#ifdef PRUEBA_REDES                          /* una red que no existe va primero */
    memmove(s_red + 1, s_red, sizeof s_red - sizeof *s_red); memset(s_red, 0, sizeof *s_red); strcpy(s_red[0].ssid, "LoloNoExiste"); s_n++;
#endif
}
static int agrega(const wifi_config_t *c)
{
    conocida_t r = { 0 };
    memcpy(r.ssid, c->sta.ssid, sizeof c->sta.ssid);
    memcpy(r.clave, c->sta.password, sizeof c->sta.password);
    if (s_solo) { memset(s_red, 0, sizeof s_red); s_n = 0; }
    int i = 0;
    while (i < s_n && strcmp(s_red[i].ssid, r.ssid)) i++;
    if (i == REDES) i = s_pagina && s_cual == REDES - 1 ? REDES - 2 : REDES - 1;      /* llena: la nueva reemplaza a la ultima que no este en uso */
    s_red[i] = r;
    if (i == s_n) s_n++;
    escribir();
    return i;
}
static void guardar(const wifi_config_t *c) { s_cual = agrega(c); }
static void usar(int i)
{
    static wifi_config_t c;
    memset(&c, 0, sizeof c);
    memcpy(c.sta.ssid, s_red[i].ssid, sizeof c.sta.ssid);
    memcpy(c.sta.password, s_red[i].clave, sizeof c.sta.password);
    c.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;   /* los celulares nuevos usan WPA3 */
    if (i != s_cual) s_mismo = 0;
    s_cual = i;
    esp_wifi_set_config(WIFI_IF_STA, &c);
}
static void elegir(void)                     /* despues de buscar */
{
    uint16_t n = 30; int mejor = -1, fuerza = -127;
    wifi_ap_record_t *ap = calloc(n, sizeof *ap);
    if (!ap || esp_wifi_scan_get_ap_records(&n, ap) != ESP_OK) n = 0;
    for (int i = 0; i < s_n && fuerza <= DEBIL; i++) {
        if (s_malas >> i & 1) continue;
        for (int j = 0; j < n; j++) if (!strcmp(s_red[i].ssid, (char *)ap[j].ssid) && ap[j].rssi > fuerza) { fuerza = ap[j].rssi; mejor = i; }
    }
    free(ap);
    if (mejor < 0) { s_malas = 0; mejor = (s_cual + 1) % s_n; }      /* ninguna a la vista: prueba igual, puede estar oculta */
    ESP_LOGI(TAG, "%u redes cerca, pruebo la guardada %d (%d dBm)", n, mejor + 1, fuerza);
    usar(mejor);
    esp_wifi_connect();
}
void red_nombre(char *o, size_t n) { strlcpy(o, s_estado == RED_LISTA && s_cual < s_n ? s_red[s_cual].ssid : "", n); }
void red_agregar(void)
{
    nvs_handle_t h;
    if (nvs_open("red", NVS_READWRITE, &h) == ESP_OK) { nvs_set_u8(h, "agregar", 1); nvs_commit(h); nvs_close(h); }
    esp_restart();
}
void red_salir(void) { if (s_portal && s_n && !s_probando) esp_restart(); }
static bool pidio_agregar(void)
{
    nvs_handle_t h; uint8_t v = 0;
    if (nvs_open("red", NVS_READWRITE, &h) != ESP_OK) return false;
    if (nvs_get_u8(h, "agregar", &v) == ESP_OK) { nvs_erase_key(h, "agregar"); nvs_commit(h); }
    nvs_close(h);
    return v == 1;
}
static void reiniciar(void *a) { if (s_estado == RED_GUARDADA) esp_restart(); else red_salir(); }
static void cerrar_portal(void *a)
{
    if (s_web) { httpd_stop(s_web); s_web = NULL; }
    s_portal = false;
    esp_wifi_set_mode(WIFI_MODE_STA);
    ESP_LOGI(TAG, "red temporal cerrada");
}
static void reintentar(void *a)
{
    if (s_portal || s_fallos < 2 || esp_wifi_scan_start(NULL, false) != ESP_OK) esp_wifi_connect();
}

static void evento(void *arg, esp_event_base_t base, int32_t id, void *d)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START && !s_portal) esp_wifi_connect();
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        int motivo = ((wifi_event_sta_disconnected_t *)d)->reason;
        ESP_LOGW(TAG, "sin conexion, motivo %d", motivo);
        if (s_portal && !s_probando) return;
        s_fallos++;
        if (s_portal && s_fallos >= 3) {
            s_probando = false;
            if (motivo == WIFI_REASON_NO_AP_FOUND) {      /* no esta a la vista, como un punto de acceso apagado: se guarda para despues */
                guardar(&s_nueva); s_estado = RED_GUARDADA;
                esp_timer_stop(s_reinicio); esp_timer_start_once(s_reinicio, 6000 * 1000);
            } else { s_error = true; s_estado = RED_PORTAL; }
            return;
        }
        s_estado = RED_CONECTANDO;
        /* con senal debil el saludo falla a veces: tres oportunidades antes de pasar a otra */
        if (!s_portal && s_fallos > 1 && (motivo == WIFI_REASON_NO_AP_FOUND || ++s_mismo >= 3)) { s_malas |= 1u << s_cual; s_mismo = 0; }
        esp_timer_stop(s_reintento);
        esp_timer_start_once(s_reintento, (s_portal || s_fallos == 1 ? 500 : 2000) * 1000);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        if (!s_portal && s_n && s_estado != RED_LISTA) elegir();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(TAG, "conectado, ip " IPSTR, IP2STR(&((ip_event_got_ip_t *)d)->ip_info.ip));
        s_fallos = 0; s_malas = 0; s_mismo = 0; s_estado = RED_LISTA;
        if (s_portal && s_probando) { s_probando = false; guardar(&s_nueva); esp_timer_stop(s_reinicio); esp_timer_start_once(s_cierre, 4000 * 1000); }
        static bool hora;
        if (!hora) { hora = true; esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org"); esp_netif_sntp_init(&c); }
    }
}
static void escapar(char *o, size_t n, const char *s)
{
    size_t k = 0;
    for (; *s && k + 7 < n; s++) {
        if (strchr("<>&\"'", *s)) k += snprintf(o + k, n - k, "&#%d;", *s); else o[k++] = *s;
    }
    o[k] = 0;
}
static const char CABEZA[] = "<!DOCTYPE html><html lang=es><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Lolo</title>"
    "<style>*{box-sizing:border-box}body{margin:0;padding:32px 20px;font:17px/1.5 system-ui;background:#120b2e;color:#fff}main{max-width:420px;margin:auto}h1{font-size:30px;margin:0 0 8px}"
    "small{display:block;margin-top:6px;color:#b9aec8}label{display:block;margin:20px 0 6px}select,input{width:100%;padding:14px;font:inherit;border:0;border-radius:12px;background:#fff;color:#120b2e}"
    "button{width:100%;margin-top:26px;padding:15px;font:600 17px system-ui;border:0;border-radius:12px;background:#ff2f6e;color:#fff}</style><main>";
static esp_err_t pagina(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(r, CABEZA);
    httpd_resp_sendstr_chunk(r, "<h1>Conecta a Lolo</h1><p>Elige tu Wi-Fi. Debe ser de 2.4 GHz.</p><p>Para el punto de acceso de este celular, escribe su nombre exacto en <b>Otra red</b>. Lolo lo guarda aunque est&eacute; apagado.</p><form method=post action=/guardar><label for=s>Red</label><select id=s name=s>");
    if (!s_probando) esp_wifi_scan_start(NULL, true);
    uint16_t n = 20;
    wifi_ap_record_t *ap = calloc(n, sizeof *ap);
    if (ap && esp_wifi_scan_get_ap_records(&n, ap) == ESP_OK) for (int i = 0; i < n; i++) {
        bool rep = !ap[i].ssid[0];
        for (int j = 0; j < i; j++) rep |= !strcmp((char *)ap[i].ssid, (char *)ap[j].ssid);
        if (rep) continue;
        char e[240]; escapar(e, sizeof e, (char *)ap[i].ssid);
        httpd_resp_sendstr_chunk(r, "<option>"); httpd_resp_sendstr_chunk(r, e); httpd_resp_sendstr_chunk(r, "</option>");
    }
    free(ap);
    httpd_resp_sendstr_chunk(r, "</select><label for=o>Otra red (opcional)</label><input id=o name=o maxlength=32 autocapitalize=none><label for=c>Clave</label><input id=c name=c type=password maxlength=63><label><input type=checkbox name=x value=1 style='width:auto'> Olvidar las otras redes guardadas</label><button>Conectar</button></form></main></html>");
    return httpd_resp_sendstr_chunk(r, NULL);
}
static bool campo(const char *b, const char *k, char *o, size_t n)   /* application/x-www-form-urlencoded */
{
    size_t kl = strlen(k), i = 0;
    for (const char *p = b; p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
        if (strncmp(p, k, kl) || p[kl] != '=') continue;
        for (p += kl + 1; *p && *p != '&'; p++) {
            char c = *p == '+' ? ' ' : *p;
            if (*p == '%' && p[1] && p[2]) { char x[3] = { p[1], p[2], 0 }; c = strtol(x, NULL, 16); p += 2; }
            if (i >= n) return false;
            o[i++] = c;
        }
        break;
    }
    return i > 0;
}
static void probar(const wifi_config_t *c)
{
    s_nueva = *c; s_fallos = 0; s_probando = true; s_estado = RED_CONECTANDO;
    esp_wifi_disconnect();
    esp_wifi_set_config(WIFI_IF_STA, &s_nueva);
    esp_timer_stop(s_reintento);
    esp_timer_start_once(s_reintento, 800 * 1000);
}
static esp_err_t recibir(httpd_req_t *r)
{
    char b[512] = { 0 };
    int t = 0;
    if (r->content_len >= sizeof b) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Demasiado largo");
    while (t < r->content_len) { int n = httpd_req_recv(r, b + t, r->content_len - t); if (n <= 0) return ESP_FAIL; t += n; }
    wifi_config_t c = { 0 };
    if (!campo(b, "o", (char *)c.sta.ssid, sizeof c.sta.ssid)) { memset(&c, 0, sizeof c); campo(b, "s", (char *)c.sta.ssid, sizeof c.sta.ssid); }
    campo(b, "c", (char *)c.sta.password, sizeof c.sta.password - 1);
    char x[4] = { 0 };
    s_solo = campo(b, "x", x, sizeof x - 1);
    c.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    memset(b, 0, sizeof b);
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(r, CABEZA);
    httpd_resp_sendstr_chunk(r, c.sta.ssid[0] ? "<h1>Listo</h1><p>Mira la pantalla de Lolo. Si la clave no sirve, vuelve a esta p&aacute;gina e intenta de nuevo.</p></main></html>" : "<h1>Falta la red</h1><p>Vuelve y elige una.</p></main></html>");
    httpd_resp_sendstr_chunk(r, NULL);
    if (c.sta.ssid[0]) probar(&c);
    return ESP_OK;
}
/* Pagina en la red de siempre: el celular no tiene que cambiarse de Wi-Fi. La direccion lleva un numero al azar. */
static esp_err_t pagina2(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(r, CABEZA);
    httpd_resp_sendstr_chunk(r, "<h1>Lolo fuera de casa</h1><p>Para que use los datos de tu iPhone.</p><form method=post>"
        "<label for=o>Nombre del iPhone</label><input id=o name=o maxlength=32 required autocapitalize=none autocorrect=off spellcheck=false>"
        "<small>Ajustes, General, Informaci&oacute;n, Nombre. Mant&eacute;n presionado para copiarlo.</small>"
        "<label for=c>Contrase&ntilde;a del punto de acceso</label><input id=c name=c minlength=8 maxlength=63 required autocapitalize=none autocorrect=off spellcheck=false>"
        "<small>Ajustes, Punto de acceso personal, Contrase&ntilde;a Wi-Fi.</small><button>Guardar</button></form></main></html>");
    return httpd_resp_sendstr_chunk(r, NULL);
}
static esp_err_t recibir2(httpd_req_t *r)
{
    char b[512] = { 0 };
    int t = 0;
    if (r->content_len >= sizeof b) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Demasiado largo");
    while (t < r->content_len) { int n = httpd_req_recv(r, b + t, r->content_len - t); if (n <= 0) return ESP_FAIL; t += n; }
    wifi_config_t c = { 0 };
    bool bien = campo(b, "o", (char *)c.sta.ssid, sizeof c.sta.ssid) && campo(b, "c", (char *)c.sta.password, sizeof c.sta.password - 1) && strlen((char *)c.sta.password) >= 8;
    memset(b, 0, sizeof b);
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(r, CABEZA);
    httpd_resp_sendstr_chunk(r, bien ? "<h1>Guardado</h1><p>Cuando salgas, abre Ajustes, <b>Punto de acceso personal</b>, activa <b>Permitir a otros conectarse</b> y <b>Maximizar compatibilidad</b>, y deja esa pantalla abierta hasta que Lolo se conecte.</p></main></html>"
        : "<h1>Falta algo</h1><p>Escribe el nombre y la contrase&ntilde;a, de 8 letras o m&aacute;s. Vuelve atr&aacute;s e intenta de nuevo.</p></main></html>");
    httpd_resp_sendstr_chunk(r, NULL);
    if (bien) { s_solo = false; agrega(&c); s_pagina = 2; ESP_LOGI(TAG, "red agregada desde la pagina, van %d", s_n); }
    memset(&c, 0, sizeof c);
    return ESP_OK;
}
bool red_pagina_abrir(void)
{
    esp_netif_ip_info_t ip;
    if (s_estado != RED_LISTA || esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip) != ESP_OK) return false;
    red_pagina_cerrar();
    httpd_config_t h = HTTPD_DEFAULT_CONFIG();
    h.stack_size = 8192; h.lru_purge_enable = true;
    if (httpd_start(&s_web2, &h) != ESP_OK) { s_web2 = NULL; return false; }
    snprintf(s_ruta, sizeof s_ruta, "/%08lu", (unsigned long)(esp_random() % 100000000));
    snprintf(s_url, sizeof s_url, "http://" IPSTR "%s", IP2STR(&ip.ip), s_ruta);
    httpd_register_uri_handler(s_web2, &(httpd_uri_t){ .uri = s_ruta, .method = HTTP_GET, .handler = pagina2 });
    httpd_register_uri_handler(s_web2, &(httpd_uri_t){ .uri = s_ruta, .method = HTTP_POST, .handler = recibir2 });
    s_pagina = 1;
    ESP_LOGI(TAG, "pagina abierta en la red de siempre");
#ifdef PRUEBA_PAGINA
    ESP_LOGW(TAG, "prueba url %s", s_url);
#endif
    return true;
}
void red_pagina_cerrar(void) { if (s_web2) { httpd_stop(s_web2); s_web2 = NULL; } s_pagina = 0; }
int red_pagina(void) { return s_pagina; }
const char *red_pagina_url(void) { return s_url; }
static esp_err_t a_inicio(httpd_req_t *r, httpd_err_code_t e)   /* portal cautivo */
{
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    return httpd_resp_sendstr(r, "Lolo");
}
static void dns(void *a)       /* toda direccion lleva a la pagina de Lolo */
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in d = { .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY) }, o;
    struct timeval tv = { .tv_sec = 1 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    if (s >= 0 && bind(s, (struct sockaddr *)&d, sizeof d) == 0) while (s_portal) {
        uint8_t b[300]; socklen_t l = sizeof o;
        int n = recvfrom(s, b, sizeof b - 16, 0, (struct sockaddr *)&o, &l);
        if (n < 17 || (b[2] & 0x80) || b[4] || b[5] != 1) continue;
        int f = 12;
        while (f < n && b[f]) f += b[f] + 1;
        f += 5;
        if (f > n) continue;
        bool es_a = b[f - 4] == 0 && b[f - 3] == 1;
        b[2] = 0x84 | (b[2] & 1); b[3] = 0; b[6] = 0; b[7] = es_a; memset(b + 8, 0, 4);
        if (es_a) { const uint8_t r[16] = { 0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 30, 0, 4, 192, 168, 4, 1 }; memcpy(b + f, r, 16); f += 16; }
        sendto(s, b, f, 0, (struct sockaddr *)&o, l);
    }
    if (s >= 0) close(s);
    vTaskDelete(NULL);
}
void red_iniciar(void)
{
    setenv("TZ", "<-05>5", 1); tzset();        /* Colombia */
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    const wifi_init_config_t ini = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ini));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, evento, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, evento, NULL);
    esp_timer_create(&(esp_timer_create_args_t){ .callback = cerrar_portal, .name = "cierre" }, &s_cierre);
    esp_timer_create(&(esp_timer_create_args_t){ .callback = reintentar, .name = "reintento" }, &s_reintento);
    esp_timer_create(&(esp_timer_create_args_t){ .callback = reiniciar, .name = "reinicio" }, &s_reinicio);
    leer();
    bool agregar = pidio_agregar();
#if defined PRUEBA_REDES && PRUEBA_REDES == 2
    agregar = esp_reset_reason() != ESP_RST_SW;
#endif
    ESP_LOGI(TAG, "%d redes guardadas", s_n);
    if (s_n && !agregar) {
        esp_wifi_set_mode(WIFI_MODE_STA);
        usar(0);
        ESP_ERROR_CHECK(esp_wifi_start());
        esp_wifi_set_ps(WIFI_PS_NONE);         /* la voz necesita la radio despierta; main.c ahorra al dormir */
        return;
    }
    uint8_t m[6];
    esp_read_mac(m, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ap, sizeof s_ap, "Lolo-%02X%02X", m[4], m[5]);
    s_portal = true; s_estado = RED_PORTAL;
    if (s_n) esp_timer_start_periodic(s_reinicio, 600ULL * 1000 * 1000);      /* si nadie la usa, vuelve a la normalidad */
    wifi_config_t ap = { .ap = { .max_connection = 2, .channel = 1, .authmode = WIFI_AUTH_WPA2_PSK } };
    esp_wifi_set_mode(WIFI_MODE_APSTA);        /* la radio encendida da numeros al azar de verdad */
    snprintf(s_clave, sizeof s_clave, "%08lu", (unsigned long)(esp_random() % 100000000));
    strcpy((char *)ap.ap.ssid, s_ap); ap.ap.ssid_len = strlen(s_ap); strcpy((char *)ap.ap.password, s_clave);
    snprintf(s_qr, sizeof s_qr, "WIFI:T:WPA;S:%s;P:%s;;", s_ap, s_clave);
    esp_wifi_set_config(WIFI_IF_AP, &ap);
    ESP_ERROR_CHECK(esp_wifi_start());
    httpd_config_t h = HTTPD_DEFAULT_CONFIG();
    h.stack_size = 8192; h.lru_purge_enable = true;
    if (httpd_start(&s_web, &h) == ESP_OK) {
        httpd_register_uri_handler(s_web, &(httpd_uri_t){ .uri = "/", .method = HTTP_GET, .handler = pagina });
        httpd_register_uri_handler(s_web, &(httpd_uri_t){ .uri = "/guardar", .method = HTTP_POST, .handler = recibir });
        httpd_register_err_handler(s_web, HTTPD_404_NOT_FOUND, a_inicio);
    }
    xTaskCreate(dns, "dns", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "red temporal %s abierta", s_ap);
#if defined PRUEBA_REDES && PRUEBA_REDES == 2
    vTaskDelay(pdMS_TO_TICKS(4000)); probar(&(wifi_config_t){ .sta = { .ssid = "LoloApagada", .password = "12345678" } });
#endif
}
