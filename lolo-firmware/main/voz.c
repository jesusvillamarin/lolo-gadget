/* Microfono y altavoz de Lolo, unidos al servidor por un WebSocket cifrado.
 * Audio en ambos sentidos: mono, 16 kHz, comprimido 4 a 1 con IMA ADPCM (8 KB por segundo), para que
 * funcione con Wi-Fi debil. Lo grabado se guarda completo: si la conexion se cae, se reenvia. */
#include "voz.h"
#include "ajustes.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "bsp/esp-bsp.h"
#include "cJSON.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "red.h"
#include "servidor_local.h"      /* SERVIDOR_URI y SERVIDOR_CLAVE; no se sube a git */

static const char *TAG = "voz";
#define HZ 16000
#define TRAMO 320                            /* 20 ms */
#define COLA_VOZ (HZ * 2 * 60)               /* un minuto de respuesta, en PSRAM */
#define GRABA_MAX (HZ / 2 * 90)              /* 90 segundos comprimidos, en PSRAM */
#define TROZO 800                            /* 100 ms comprimidos */
#define SIN_RED_MAX_MS 20000
#define ESPERA_MAX_MS 60000

static esp_websocket_client_handle_t s_ws;
static esp_codec_dev_handle_t s_spk, s_mic;
static StreamBufferHandle_t s_sale;
static uint8_t *s_rec;                       /* lo que la persona dijo en este turno */
static volatile int s_rec_n;
static volatile uint32_t s_turno, s_conexion;
static SemaphoreHandle_t s_llave;
static volatile voz_t s_estado;
static volatile bool s_hay_ws, s_grabando, s_soltado, s_completa, s_callar, s_oyo;
static volatile int s_nivel, s_pico;
static volatile float s_refuerzo;            /* dB que se suman por programa, encima del maximo del chip */
static volatile bool s_tono, s_muestra, s_pide_muestra, s_olvido;
static struct { int8_t a; int16_t v; } s_orden[8];      /* ajustes pedidos de lejos o hablando; los pone la red y los saca main.c */
static volatile uint8_t s_orden_de, s_orden_a;
static volatile int s_regalo, s_regalo_tipo, s_regalo_n, s_recibio;
static volatile bool s_dormida, s_q_oreja, s_q_boca;      /* audio apagado para ahorrar bateria */
static volatile bool s_callada, s_local;      /* s_local: el turno es un eco y no sale de la placa */
static const nota_t PITIDO[] = { { 880, 120 } };
static const nota_t *volatile s_mel = PITIDO;
static volatile int s_mel_n = 1;
static TaskHandle_t s_oreja;
static char s_pedido[96], s_aviso[160];
static volatile uint32_t s_desde, s_inicio, s_palabra;      /* s_palabra: la ultima vez que dijo algo, o que empezo a oirse */
static volatile bool s_dijo;
static char s_oido[256], s_error[64];

/* Cartas de papa: una se oye y la otra va llegando. */
#define CARTA_MAX 240000                     /* 30 segundos */
static struct { uint8_t *d; int n, id; bool oida, dibujo; } s_carta[2];
static volatile int s_lee, s_llega_n = -1, s_llega_de, s_llega_id;      /* s_lee: la que se puede oir; s_llega_n: -1 = no esta llegando ninguna */
static volatile bool s_leyendo, s_lista, s_fuerte, s_cortada, s_llega_dibujo;
static volatile int s_visto, s_sonar = -1;
static char s_informe[480], s_plan[400], s_codigo[12], s_url[96];

static uint32_t ahora(void) { return esp_timer_get_time() / 1000; }
voz_t voz_estado(void) { return s_estado; }
bool voz_conectada(void) { return s_hay_ws; }
int voz_nivel(void) { return s_nivel; }
uint32_t voz_silencio(void) { uint32_t p = s_palabra; return s_hay_ws && s_estado == VOZ_ESCUCHA ? ahora() - p : 0; }
bool voz_dijo_algo(void) { return s_dijo; }
void voz_volumen(int p)
{
    if (s_fuerte) p = 90;
    else if (AJ.juguete && p > 70) p = 70;   /* oidos pequenos */
    s_refuerzo = p > 70 ? (p - 70) * 0.4f : 0;
    if (s_spk) esp_codec_dev_set_out_vol(s_spk, p);
}
void voz_fuerte(bool si) { s_fuerte = si; voz_volumen(AJ.vol); }
uint32_t voz_conexion(void) { return s_hay_ws ? s_conexion : 0; }
int voz_sonar(void) { int v = s_sonar; if (v >= 0) s_sonar = -1; return v; }
/* Copia un texto que dejo la red y lo borra. */
static bool sacar(char *de, char *o, size_t n)
{
    xSemaphoreTake(s_llave, portMAX_DELAY);
    bool hay = de[0]; if (hay) strlcpy(o, de, n); de[0] = 0;
    xSemaphoreGive(s_llave);
    return hay;
}
static void dejar(char *en, const char *s, size_t n) { xSemaphoreTake(s_llave, portMAX_DELAY); strlcpy(en, s, n); xSemaphoreGive(s_llave); }
bool voz_plan(char *o, size_t n) { return sacar(s_plan, o, n); }
bool voz_codigo(char *c, size_t n, char *u, size_t m) { return sacar(s_codigo, c, n) && sacar(s_url, u, m); }
bool voz_informar(const char *j) { if (!s_hay_ws) return false; dejar(s_informe, j, sizeof s_informe); return true; }
carta_t voz_carta(void)
{
    if (s_lista && !s_leyendo) { s_lee ^= 1; s_lista = false; }      /* la nueva reemplaza a la vieja cuando nadie la esta oyendo */
    return !s_carta[s_lee].n ? CARTA_NO : s_carta[s_lee].oida ? CARTA_OIDA : CARTA_NUEVA;
}
bool voz_carta_dibujo(void) { return voz_carta() != CARTA_NO && s_carta[s_lee].dibujo; }
int voz_carta_copiar(uint8_t *d, int max, int *id)
{
    if (!voz_carta_dibujo() || s_carta[s_lee].n > max) return 0;
    *id = s_carta[s_lee].id; memcpy(d, s_carta[s_lee].d, s_carta[s_lee].n);
    return s_carta[s_lee].n;
}
void voz_carta_vista(int id) { for (int i = 0; i < 2; i++) if (s_carta[i].n && s_carta[i].id == id && !s_carta[i].oida) { s_carta[i].oida = true; s_visto = id; } }
void voz_microfono(int n) { if (s_mic) esp_codec_dev_set_in_gain(s_mic, n == 0 ? 24 : n == 1 ? 30 : 36); }
void voz_melodia(const nota_t *n, int k) { if (s_estado == VOZ_NADA && !s_dormida) { s_mel = n; s_mel_n = k; s_tono = true; } }
void voz_tono(void) { voz_melodia(PITIDO, 1); }
void voz_muestra(void)
{
    if (!s_hay_ws || !s_spk || s_estado == VOZ_ESCUCHA || s_estado == VOZ_PIENSA) return;
    s_callar = true; s_completa = false; s_oyo = false; s_muestra = true; s_local = false; s_desde = ahora();
    s_estado = VOZ_PIENSA; s_pide_muestra = true;
}
bool voz_pedir(const char *j)
{
    if (!s_hay_ws || s_pedido[0]) return false;
    s_olvido = false; strlcpy(s_pedido, j, sizeof s_pedido);
    return true;
}
bool voz_aviso(char *o, size_t n) { return sacar(s_aviso, o, n); }
void voz_callada(bool si) { s_callada = si; }
bool voz_olvido(void) { bool o = s_olvido; s_olvido = false; return o; }
bool voz_orden(int *a, int *v)
{
    if (s_orden_de == s_orden_a) return false;
    *a = s_orden[s_orden_de].a; *v = s_orden[s_orden_de].v; s_orden_de = (s_orden_de + 1) % 8;
    return true;
}
static void ordenar(int a, int v) { int k = (s_orden_a + 1) % 8; if (k != s_orden_de) { s_orden[s_orden_a].a = a; s_orden[s_orden_a].v = v; s_orden_a = k; } }
int voz_regalo(int *tipo, int *n) { int id = s_regalo; if (id) { *tipo = s_regalo_tipo; *n = s_regalo_n; s_regalo = 0; } return id; }
void voz_recibio(int id) { s_recibio = id; }
void voz_oido(char *o, size_t n) { xSemaphoreTake(s_llave, portMAX_DELAY); strlcpy(o, s_oido, n); xSemaphoreGive(s_llave); }
static void fallar(const char *s)
{
    xSemaphoreTake(s_llave, portMAX_DELAY); strlcpy(s_error, s, sizeof s_error); xSemaphoreGive(s_llave);
    s_estado = VOZ_NADA;
}
bool voz_error(char *o, size_t n)
{
    xSemaphoreTake(s_llave, portMAX_DELAY);
    bool hay = s_error[0]; strlcpy(o, s_error, n); s_error[0] = 0;
    xSemaphoreGive(s_llave);
    return hay;
}
static bool mandar(const char *j) { return esp_websocket_client_send_text(s_ws, j, strlen(j), pdMS_TO_TICKS(2000)) >= 0; }

/* IMA ADPCM, igual que src/adpcm.ts del servidor. */
typedef struct { int valor, indice; } adpcm_t;
static const int16_t PASO[89] = { 7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
static const int8_t SALTO[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
static int adpcm_abre(adpcm_t *e, int c)
{
    int p = PASO[e->indice], d = p >> 3;
    if (c & 4) d += p;
    if (c & 2) d += p >> 1;
    if (c & 1) d += p >> 2;
    int v = e->valor + (c & 8 ? -d : d), i = e->indice + SALTO[c & 7];
    e->valor = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
    e->indice = i < 0 ? 0 : i > 88 ? 88 : i;
    return e->valor;
}
static int adpcm_cierra(adpcm_t *e, int m)
{
    int d = m - e->valor, c = 0, p = PASO[e->indice];
    if (d < 0) { c = 8; d = -d; }
    if (d >= p) { c |= 4; d -= p; }
    p >>= 1; if (d >= p) { c |= 2; d -= p; }
    p >>= 1; if (d >= p) c |= 1;
    adpcm_abre(e, c);
    return c;
}
static adpcm_t s_cod, s_dec;

#define ECO_MAX (HZ / 2 * 12)
static bool grabar(bool local)
{
    s_estado = VOZ_NADA;
    s_grabando = false;
    vTaskDelay(pdMS_TO_TICKS(25));           /* deja que la oreja termine el tramo anterior */
    s_callar = true;                         /* el altavoz se detiene y vacia su cola */
    xSemaphoreTake(s_llave, portMAX_DELAY); s_oido[0] = s_error[0] = 0; xSemaphoreGive(s_llave);
    s_soltado = false; s_completa = false; s_oyo = false; s_cortada = false; s_muestra = s_pide_muestra = false; s_desde = s_inicio = s_palabra = ahora(); s_dijo = false;
    s_rec_n = 0; s_pico = 0; s_cod = (adpcm_t){0}; s_turno++;
    s_local = local;                         /* antes de s_estado: el cartero decide con esto si envia */
    s_estado = VOZ_ESCUCHA;
    s_grabando = true;
    return true;
}
bool voz_escuchar(void) { return s_mic && red_estado() == RED_LISTA && grabar(false); }
bool voz_eco(void) { return s_mic && s_spk && grabar(true); }
bool voz_carta_oir(void)
{
    if (!s_spk || voz_carta() == CARTA_NO || s_carta[s_lee].dibujo) return false;
    grabar(true);
    s_grabando = false; s_estado = VOZ_PIENSA; s_leyendo = true; s_soltado = true;
    return true;
}
void voz_soltar(void)
{
    if (s_estado != VOZ_ESCUCHA) return;
    s_estado = VOZ_PIENSA; s_desde = ahora();
    s_grabando = false;
    vTaskDelay(pdMS_TO_TICKS(25));
    s_soltado = true;
}
void voz_cancelar(void)
{
    s_grabando = false; s_soltado = false; s_callar = s_cortada = true;
    if (s_estado != VOZ_NADA && s_hay_ws && !s_local) mandar("{\"t\":\"cancelar\"}");
    s_estado = VOZ_NADA;
}
static int fuerza(const int16_t *m, int n)
{
    float e = 0;
    for (int i = 0; i < n; i++) e += (float)m[i] * m[i];
    float db = 10 * log10f(e / n / (32768.f * 32768.f) + 1e-9f);
    int v = (db + 50) * 100 / 38;            /* de -50 a -12 dBFS */
    return v < 0 ? 0 : v > 100 ? 100 : v;
}
/* Lee el microfono siempre, para no perder la primera silaba; solo guarda mientras se presiona. */
static void oreja(void *a)
{
    static int16_t e[TRAMO * 2], m[TRAMO];
    for (;;) {
        if (s_dormida) { s_q_oreja = true; ulTaskNotifyTake(pdTRUE, portMAX_DELAY); continue; }
        if (esp_codec_dev_read(s_mic, e, sizeof e) != ESP_CODEC_DEV_OK) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }
        if (!s_grabando) continue;
        for (int i = 0; i < TRAMO; i++) m[i] = ((int)e[2 * i] + e[2 * i + 1]) / 2;
        s_nivel = fuerza(m, TRAMO);
        if (s_nivel > s_pico) s_pico = s_nivel;
#ifdef PRUEBA_FRASE                          /* prueba sin usar el microfono */
        extern const uint8_t f0[] asm("_binary_frase_adpcm_start"), f1[] asm("_binary_frase_adpcm_end");
        if (s_rec_n + TRAMO / 2 <= f1 - f0) { memcpy(s_rec + s_rec_n, f0 + s_rec_n, TRAMO / 2); s_rec_n += TRAMO / 2; }
        continue;
#endif
        if (s_rec_n + TRAMO / 2 > (s_local ? ECO_MAX : GRABA_MAX)) continue;
        for (int i = 0; i < TRAMO; i += 2) { int a4 = adpcm_cierra(&s_cod, m[i]); s_rec[s_rec_n + i / 2] = a4 | adpcm_cierra(&s_cod, m[i + 1]) << 4; }
        s_rec_n += TRAMO / 2;
    }
}
/* Repite lo grabado, sin los silencios de las puntas y mas agudo. */
static void remedar(void)
{
    static int16_t x[TRAMO], o[TRAMO];
    const int b = TRAMO / 2, total = s_rec_n / b;
    uint32_t turno = s_turno;
    int ini = -1, fin = 0, no = 0;
    adpcm_t d = { 0 };
#define SIGUE (turno == s_turno && s_estado == VOZ_PIENSA)
    for (int k = 0; k < total; k++) {
        if (!SIGUE) return;
        for (int i = 0; i < b; i++) { uint8_t c = s_rec[k * b + i]; x[2 * i] = adpcm_abre(&d, c & 15); x[2 * i + 1] = adpcm_abre(&d, c >> 4); }
        if (fuerza(x, TRAMO) > 8) { if (ini < 0) ini = k; fin = k; }
    }
    ESP_LOGI(TAG, "eco: %.1f s, voz de %.1f a %.1f", total / 50.f, ini / 50.f, fin / 50.f);
    if (ini < 0) { if (SIGUE) s_estado = VOZ_NADA; return; }
    ini = ini > 4 ? ini - 4 : 0; fin = fin + 8 < total ? fin + 8 : total - 1;
    d = (adpcm_t){ 0 };
    float fase = 0; int16_t antes = 0;
    for (int k = 0; k <= fin; k++) for (int i = 0; i < TRAMO; i++) {
        uint8_t c = s_rec[k * b + i / 2];
        int16_t v = adpcm_abre(&d, i & 1 ? c >> 4 : c & 15);
        if (k >= ini) for (; fase < 1; fase += 1.38f) {
            o[no++] = antes + (v - antes) * fase;
            if (no == TRAMO) { no = 0; while (!xStreamBufferSend(s_sale, o, sizeof o, pdMS_TO_TICKS(100))) if (s_estado == VOZ_NADA || turno != s_turno) return; }
        }
        if (k >= ini) fase -= 1;
        antes = v;
        if (!i && (turno != s_turno || s_estado == VOZ_NADA)) return;
    }
    if (turno == s_turno) s_completa = true;
}
/* La carta tal como papa la grabo. */
static void leer(void)
{
    static int16_t o[TRAMO];
    const int b = TRAMO / 2, k = s_lee, n = s_carta[k].n / b * b;
    uint32_t turno = s_turno;
    adpcm_t d = { 0 };
    while (s_callar && turno == s_turno && s_estado != VOZ_NADA) vTaskDelay(pdMS_TO_TICKS(5));      /* si no, el altavoz borraria el comienzo */
    for (int p = 0; p < n; p += b) {
        for (int i = 0; i < b; i++) { uint8_t c = s_carta[k].d[p + i]; o[2 * i] = adpcm_abre(&d, c & 15); o[2 * i + 1] = adpcm_abre(&d, c >> 4); }
        while (!xStreamBufferSend(s_sale, o, sizeof o, pdMS_TO_TICKS(100))) if (s_estado == VOZ_NADA || turno != s_turno) return;
        if (s_estado == VOZ_NADA || turno != s_turno) return;
    }
    s_completa = true;
    while (turno == s_turno && s_estado != VOZ_NADA) vTaskDelay(pdMS_TO_TICKS(20));      /* hasta que termine de sonar */
    if (turno == s_turno && !s_cortada && !s_carta[k].oida) { s_carta[k].oida = true; s_visto = s_carta[k].id; }
}
/* Manda lo grabado en trozos. Si la conexion cambia a mitad de turno, empieza de nuevo desde el principio. */
static void cartero(void *a)
{
    uint32_t turno = 0, conexion = 0, peor = 0, sin_red = 0;
    int pos = 0, vueltas = 0;
    bool abierto = false, listo = false;
    for (;;) {
        if (s_hay_ws) {
            static uint32_t saludo; static char j[sizeof s_informe];
            if (saludo != s_conexion) { uint32_t c = s_conexion; if (mandar("{\"t\":\"hola\",\"v\":\"" VERSION "\"}")) saludo = c; }
            if (s_pedido[0]) { mandar(s_pedido); s_pedido[0] = 0; }
            if (s_visto) { snprintf(j, sizeof j, "{\"t\":\"visto\",\"id\":%d}", s_visto); if (mandar(j)) s_visto = 0; }
            if (s_recibio) { snprintf(j, sizeof j, "{\"t\":\"recibio\",\"id\":%d}", s_recibio); if (mandar(j)) s_recibio = 0; }
            if (s_informe[0] && sacar(s_informe, j, sizeof j)) mandar(j);
        }
        if (s_pide_muestra) { s_pide_muestra = false; char j[48]; snprintf(j, sizeof j, "{\"t\":\"muestra\",\"f\":\"adpcm\",\"voz\":%d}", AJ.voz); if (!mandar(j)) fallar("Sin conexión"); }
        if (s_local) {                       /* eco: nada de esto se envia */
            if (s_soltado && s_estado == VOZ_PIENSA) { s_soltado = false; if (s_leyendo) { leer(); s_leyendo = false; } else remedar(); }
            else if (s_leyendo && s_estado == VOZ_NADA) s_leyendo = false;      /* la cortaron antes de empezar */
            vTaskDelay(pdMS_TO_TICKS(s_dormida ? 100 : 10)); continue;
        }
        bool activo = !s_muestra && (s_estado == VOZ_ESCUCHA || (s_estado == VOZ_PIENSA && !s_oyo)) && !s_local;      /* s_local al final: pudo empezar un eco */
        if (!activo) { vTaskDelay(pdMS_TO_TICKS(s_dormida ? 100 : 5)); continue; }
        if (turno != s_turno) { turno = s_turno; abierto = listo = false; pos = vueltas = 0; peor = 0; sin_red = 0; }
        if (!s_hay_ws) {
            if (!sin_red) sin_red = ahora();
            if (ahora() - sin_red > SIN_RED_MAX_MS && s_estado == VOZ_PIENSA) fallar("Sin conexión");
            vTaskDelay(pdMS_TO_TICKS(20)); continue;
        }
        sin_red = 0;
        if (abierto && conexion != s_conexion) { abierto = listo = false; if (++vueltas > 3) { s_grabando = false; fallar("Se cortó la conexión"); continue; } ESP_LOGW(TAG, "conexion nueva: reenvio lo grabado"); }
        if (!abierto) {
            conexion = s_conexion; pos = 0;
            char j[120];
            snprintf(j, sizeof j, "{\"t\":\"inicio\",\"f\":\"adpcm\",\"voz\":%d,\"largo\":%d,\"vol\":%d,\"brillo\":%d}", AJ.voz, AJ.largo, AJ.vol, AJ.brillo);
            if (!mandar(j)) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
            abierto = true;
        }
        if (listo) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
        bool solto = s_soltado;              /* antes de leer s_rec_n: despues de soltar ya no crece */
        int hay = s_rec_n - pos;
        if (s_local) continue;
        if (hay >= TROZO || (solto && hay > 0)) {
            int n = hay > TROZO * 4 ? TROZO * 4 : hay;
            uint32_t t = ahora();
            if (esp_websocket_client_send_bin(s_ws, (char *)s_rec + pos, n, pdMS_TO_TICKS(5000)) >= 0) pos += n;
            else vTaskDelay(pdMS_TO_TICKS(100));      /* el cliente se reconecta y se reenvia todo */
            if (ahora() - t > peor) peor = ahora() - t;
        } else if (solto) {
            if (!mandar("{\"t\":\"fin\"}")) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
            listo = true;
            int rssi = 0;
            esp_wifi_sta_get_rssi(&rssi);
            ESP_LOGI(TAG, "grabado %.1f s, volumen maximo %d de 100", pos / (HZ / 2.f), s_pico);
            ESP_LOGI(TAG, "enviados %d bytes, peor envio %lu ms, listo %lu ms tras soltar, reenvios %d, rssi %d", pos, (unsigned long)peor, (unsigned long)(ahora() - s_desde), vueltas, rssi);
        } else vTaskDelay(pdMS_TO_TICKS(10));
    }
}
static void nivelar_fijo(int16_t *m, int n)
{
    float k = powf(10, s_refuerzo / 20);
    for (int i = 0; i < n; i++) { float v = m[i] * k; m[i] = v > 32000 ? 32000 : v < -32000 ? -32000 : v; }
}
/* Iguala el volumen entre voces, suma el refuerzo elegido y limita los picos para que no distorsione. */
static void nivelar(int16_t *m, int n)
{
    static float rms = 0.08f, g = 1;
    float e = 0; int pico = 1;
    for (int i = 0; i < n; i++) { e += (float)m[i] * m[i]; if (abs(m[i]) > pico) pico = abs(m[i]); }
    float r = sqrtf(e / n) / 32768;
    if (r > 0.012f) rms += (r - rms) * (r > rms ? 0.12f : 0.03f);
    float quiero = 0.125f / rms;                     /* voz a -18 dBFS */
    if (quiero > 3) quiero = 3; else if (quiero < 0.5f) quiero = 0.5f;
    quiero *= powf(10, s_refuerzo / 20);
    float tope = 31000.f / pico, meta = quiero < tope ? quiero : tope;
    if (meta > g * 1.12f) meta = g * 1.12f;          /* sube despacio, baja de inmediato */
    float g0 = g < tope ? g : tope;
    for (int i = 0; i < n; i++) { float k = i < 32 ? g0 + (meta - g0) * i / 32 : meta; m[i] = m[i] * k; }
    g = meta;
}
static void boca(void *a)
{
    static int16_t m[TRAMO], e[TRAMO * 2];
    bool sonando = false;
    int huecos = 0;
    for (;;) {
        if (s_dormida && !sonando) { s_q_boca = true; vTaskDelay(pdMS_TO_TICKS(100)); continue; }
        if (s_callar) { xStreamBufferReset(s_sale); s_callar = false; if (sonando) { sonando = false; esp_codec_dev_set_out_mute(s_spk, true); } }
        size_t hay = xStreamBufferBytesAvailable(s_sale);
        if (s_tono) {
            s_tono = false;
            if (!sonando && s_estado == VOZ_NADA) {
                esp_codec_dev_set_out_mute(s_spk, false);
                const nota_t *nn = s_mel; int cuantas = s_mel_n;
                for (int q = 0; q < cuantas && !s_tono && !s_dormida && s_estado == VOZ_NADA; q++) {
                    int total = nn[q].ms * HZ / 1000, hz = nn[q].hz; float f = 0, r = 0;
                    for (int j = 0; j < total && !s_tono && !s_dormida && s_estado == VOZ_NADA;) {
                        for (int i = 0; i < TRAMO; i++, j++) {
                            float env = j >= total ? 0 : j < 120 ? j / 120.f : expf(-(j - 120) / (total * .45f)), v = 0;
                            if (total - j < 120 && j < total) env *= (total - j) / 120.f;
                            if (hz > 0) { f += 6.2832f * hz / HZ; if (f > 6.2832f) f -= 6.2832f; v = .85f * sinf(f) + .15f * sinf(2 * f); }
                            else if (hz < 0) { r += ((int)(esp_random() & 0xFFFF) / 32768.f - 1 - r) * (-hz / 8000.f); v = r * 1.3f; }
                            m[i] = 9000 * env * v;
                        }
                        nivelar_fijo(m, TRAMO);
                        for (int i = 0; i < TRAMO; i++) e[2 * i] = e[2 * i + 1] = m[i];
                        esp_codec_dev_write(s_spk, e, sizeof e);
                    }
                }
                memset(e, 0, sizeof e);
                for (int k = 0; k < 4; k++) esp_codec_dev_write(s_spk, e, sizeof e);
                if (!s_tono) esp_codec_dev_set_out_mute(s_spk, true);
            }
        }
        if (!sonando) {
            /* Junta 200 ms antes de empezar, salvo que la respuesta ya este completa. */
            if ((s_estado == VOZ_PIENSA) && (hay >= HZ * 2 / 5 || (s_completa && hay))) { sonando = true; s_estado = VOZ_HABLA; ESP_LOGI(TAG, "habla %lu ms tras soltar", (unsigned long)(ahora() - s_desde)); esp_codec_dev_set_out_mute(s_spk, false); }
            else {
                if (s_estado == VOZ_PIENSA && s_completa && !hay) s_estado = VOZ_NADA;
                if (s_estado == VOZ_PIENSA && ahora() - s_desde > ESPERA_MAX_MS) { mandar("{\"t\":\"cancelar\"}"); fallar("Tardó demasiado"); }
                vTaskDelay(pdMS_TO_TICKS(10)); continue;
            }
        }
        size_t n = hay >= 2 ? xStreamBufferReceive(s_sale, m, sizeof m, 0) & ~1 : 0;
        if (!n) {
            memset(e, 0, sizeof e);
            esp_codec_dev_write(s_spk, e, sizeof e);      /* silencio mientras llega mas */
            s_nivel = 0;
            if (!s_completa) huecos++;
            if (s_completa && !s_callar) {
                for (int i = 0; i < 5; i++) esp_codec_dev_write(s_spk, e, sizeof e);
                ESP_LOGI(TAG, "termino de hablar, huecos %d ms", huecos * 20); huecos = 0;
                sonando = false; esp_codec_dev_set_out_mute(s_spk, true);
                if (s_estado == VOZ_HABLA) s_estado = VOZ_NADA;
            }
            continue;
        }
        memset((uint8_t *)m + n, 0, sizeof m - n);
        s_nivel = fuerza(m, TRAMO);
        nivelar(m, TRAMO);
        for (int i = 0; i < TRAMO; i++) e[2 * i] = e[2 * i + 1] = m[i];
        esp_codec_dev_write(s_spk, e, sizeof e);
    }
}
static void llego_texto(const char *d, int n)
{
    cJSON *j = cJSON_ParseWithLength(d, n);
    const char *t = cJSON_GetStringValue(cJSON_GetObjectItem(j, "t")), *x = cJSON_GetStringValue(cJSON_GetObjectItem(j, "texto"));
    if (t && !strcmp(t, "aviso") && x) {
        /* Solo si no esta ocupada; si lo esta, no contesta y el servidor lo repite mas tarde. */
        if (s_estado == VOZ_NADA && s_spk && voz_pedir("{\"t\":\"recibido\"}")) {
            bool suena = !s_callada;         /* sin sonido, el audio que venga detras se descarta */
            if (suena) { s_muestra = true; s_local = false; s_completa = false; s_dec = (adpcm_t){0}; s_desde = ahora(); s_oyo = true; }
            xSemaphoreTake(s_llave, portMAX_DELAY); s_oido[0] = 0; strlcpy(s_aviso, x, sizeof s_aviso); xSemaphoreGive(s_llave);
            if (suena) s_estado = VOZ_PIENSA;
            ESP_LOGI(TAG, "aviso del servidor%s", suena ? "" : ", en silencio");
        }
    }
    else if (t && !strcmp(t, "oyendo")) { s_palabra = ahora(); s_dijo = true; }
    else if (t && !strcmp(t, "olvidado")) s_olvido = true;
    else if (t && !strcmp(t, "plan") && n < (int)sizeof s_plan) { char b[sizeof s_plan]; memcpy(b, d, n); b[n] = 0; dejar(s_plan, b, sizeof s_plan); }
    else if (t && !strcmp(t, "sonar")) { const cJSON *v = cJSON_GetObjectItem(j, "si"); s_sonar = cJSON_IsNumber(v) ? v->valueint != 0 : 0; }
    else if (t && !strcmp(t, "codigo")) {
        const char *c = cJSON_GetStringValue(cJSON_GetObjectItem(j, "codigo")), *u = cJSON_GetStringValue(cJSON_GetObjectItem(j, "url"));
        if (c && u) { dejar(s_url, u, sizeof s_url); dejar(s_codigo, c, sizeof s_codigo); }
    }
    else if (t && !strcmp(t, "mensaje")) {
        const cJSON *id = cJSON_GetObjectItem(j, "id"), *l = cJSON_GetObjectItem(j, "n");
        const char *tipo = cJSON_GetStringValue(cJSON_GetObjectItem(j, "tipo"));
        bool sirve = cJSON_IsNumber(id) && cJSON_IsNumber(l) && l->valueint > 0 && l->valueint <= CARTA_MAX && s_carta[0].d;
        int k = s_lee, q = sirve ? id->valueint : 0;
        s_llega_n = -1;
        if (!sirve) {}                       /* al reconectarse el servidor la repite: la que ya esta aqui no se vuelve a guardar */
        else if (s_carta[k].n && s_carta[k].id == q) { if (s_carta[k].oida) s_visto = q; }
        else if (!s_lista || s_carta[k ^ 1].id != q) { s_lista = false; s_llega_id = q; s_llega_de = l->valueint; s_llega_dibujo = tipo && !strcmp(tipo, "dibujo"); s_llega_n = 0; }
    }
    else if (t && !strcmp(t, "mensaje_fin")) s_llega_n = -1;      /* si llego entera ya se guardo */
    else if (t && (!strcmp(t, "ajuste") || !strcmp(t, "poner"))) {      /* hablando se cambian los cuatro primeros; desde el panel, todos */
        const cJSON *k = cJSON_GetObjectItem(j, "k"), *v = cJSON_GetObjectItem(j, "v");
        static const struct { const char *n; int a; } K[] = { { "volumen", AJ_VOLUMEN }, { "brillo", AJ_BRILLO }, { "respuestas", AJ_LARGO }, { "voz", AJ_VOZ }, { "microfono", AJ_MIC }, { "dormir", AJ_DORMIR }, { "boton", AJ_BOTON }, { "mascota", AJ_JUGUETE } };
        for (int i = 0; i < (t[0] == 'p' ? 8 : 4); i++) if (cJSON_IsString(k) && cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint <= 100 && !strcmp(k->valuestring, K[i].n)) ordenar(K[i].a, v->valueint);
    }
    else if (t && !strcmp(t, "regalo")) {
        const cJSON *id = cJSON_GetObjectItem(j, "id"), *k = cJSON_GetObjectItem(j, "n");
        const char *tipo = cJSON_GetStringValue(cJSON_GetObjectItem(j, "tipo"));
        if (cJSON_IsNumber(id) && cJSON_IsNumber(k) && tipo) { s_regalo_tipo = !strcmp(tipo, "disfraz"); s_regalo_n = k->valueint; s_regalo = id->valueint; }
    }
    else if (t && s_estado != VOZ_ESCUCHA && !s_local) {
        if (!strcmp(t, "oido") && x) { s_dec = (adpcm_t){0}; s_oyo = true; ESP_LOGI(TAG, "entendido %lu ms tras soltar", (unsigned long)(ahora() - s_desde)); xSemaphoreTake(s_llave, portMAX_DELAY); strlcpy(s_oido, x, sizeof s_oido); xSemaphoreGive(s_llave); }
        else if (!strcmp(t, "fin")) s_completa = true;
        else if (!strcmp(t, "error") && s_estado != VOZ_NADA) { s_callar = true; fallar(x ? x : "Algo falló"); }
    }
    cJSON_Delete(j);
}
static void evento(void *a, esp_event_base_t b, int32_t id, void *p)
{
    esp_websocket_event_data_t *d = p;
    if (id == WEBSOCKET_EVENT_CONNECTED) { s_conexion++; s_palabra = ahora(); s_hay_ws = true; ESP_LOGI(TAG, "servidor conectado"); }
    else if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_CLOSED) {
        if (s_hay_ws) ESP_LOGW(TAG, "servidor desconectado");
        s_hay_ws = false; s_llega_n = -1;
        if (s_estado == VOZ_PIENSA && s_oyo && !s_completa) { s_oyo = false; s_callar = true; }      /* aun no sonaba: se reenvia */
        else if (s_estado == VOZ_HABLA) s_completa = true;
    } else if (id == WEBSOCKET_EVENT_DATA && d->data_len > 0) {
        if (d->op_code == 1 && d->payload_offset == 0 && d->data_len == d->payload_len) llego_texto(d->data_ptr, d->data_len);
        else if ((d->op_code == 2 || d->op_code == 0) && s_llega_n >= 0) {
            int k = s_lee ^ 1, n = s_llega_n + d->data_len;
            if (n <= s_llega_de) { memcpy(s_carta[k].d + s_llega_n, d->data_ptr, d->data_len); s_llega_n = n; }
            else s_llega_n = -1;
            if (n == s_llega_de) { s_carta[k].n = n; s_carta[k].id = s_llega_id; s_carta[k].oida = false; s_carta[k].dibujo = s_llega_dibujo; s_lista = true; s_llega_n = -1; ESP_LOGI(TAG, "%s de papa: %d bytes", s_llega_dibujo ? "dibujo" : "carta", n); }
        }
        else if ((d->op_code == 2 || d->op_code == 0) && s_oyo && (s_estado == VOZ_PIENSA || s_estado == VOZ_HABLA)) {
            static int16_t m[512];
            for (int i = 0; i < d->data_len;) {
                int n = 0;
                for (; n < 512 && i < d->data_len; i++) { uint8_t c = d->data_ptr[i]; m[n++] = adpcm_abre(&s_dec, c & 15); m[n++] = adpcm_abre(&s_dec, c >> 4); }
                xStreamBufferSend(s_sale, m, n * 2, pdMS_TO_TICKS(5000));   /* si la cola se llena, la red espera */
            }
        }
    }
}
/* Apaga o enciende microfono, altavoz y su reloj. Se llama desde main.c. */
void voz_dormir(bool si)
{
    static const esp_codec_dev_sample_info_t f = { .bits_per_sample = 16, .channel = 2, .sample_rate = HZ };
    if (!s_mic || !s_oreja || si == s_dormida || (si && s_estado != VOZ_NADA)) return;
    if (si) {
        s_q_oreja = s_q_boca = false; s_dormida = true;
        for (int i = 0; i < 40 && !(s_q_oreja && s_q_boca); i++) vTaskDelay(pdMS_TO_TICKS(5));
        if (!s_q_oreja || !s_q_boca) { s_dormida = false; xTaskNotifyGive(s_oreja); return; }
        esp_codec_dev_close(s_mic); esp_codec_dev_close(s_spk);
    } else {
        int e = esp_codec_dev_open(s_spk, (esp_codec_dev_sample_info_t *)&f) | esp_codec_dev_open(s_mic, (esp_codec_dev_sample_info_t *)&f);
        if (e) ESP_LOGE(TAG, "el audio no desperto: %d", e);
        voz_microfono(AJ.mic); voz_volumen(AJ.vol); esp_codec_dev_set_out_mute(s_spk, true);
        s_dormida = false; xTaskNotifyGive(s_oreja);
    }
}
static void conectar(void *a)
{
    while (red_estado() != RED_LISTA) vTaskDelay(pdMS_TO_TICKS(300));
    const esp_websocket_client_config_t c = {
        .uri = SERVIDOR_URI, .headers = "Authorization: Bearer " SERVIDOR_CLAVE "\r\n", .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096, .task_stack = 6144, .task_prio = 6, .task_core_id_set = true, .task_core_id = 0, .reconnect_timeout_ms = 500, .network_timeout_ms = 10000,
        .ping_interval_sec = 20, .pingpong_timeout_sec = 50,
    };
    s_ws = esp_websocket_client_init(&c);
    esp_websocket_register_events(s_ws, WEBSOCKET_EVENT_ANY, evento, NULL);
    esp_websocket_client_start(s_ws);
    vTaskDelete(NULL);
}
void voz_iniciar(void)
{
    s_llave = xSemaphoreCreateMutex();
    s_sale = xStreamBufferCreateWithCaps(COLA_VOZ, 1, MALLOC_CAP_SPIRAM);
    s_rec = heap_caps_malloc(GRABA_MAX, MALLOC_CAP_SPIRAM);
    uint8_t *c2 = heap_caps_malloc(CARTA_MAX * 2, MALLOC_CAP_SPIRAM);
    if (c2) { s_carta[0].d = c2; s_carta[1].d = c2 + CARTA_MAX; }
    const i2s_std_config_t c = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = { .mclk = BSP_I2S_MCLK, .bclk = BSP_I2S_SCLK, .ws = BSP_I2S_LCLK, .dout = BSP_I2S_DOUT, .din = BSP_I2S_DSIN },
    };
    if (!s_llave || !s_sale || !s_rec || bsp_audio_init(&c) != ESP_OK) { ESP_LOGE(TAG, "audio no disponible"); return; }
    s_spk = bsp_audio_codec_speaker_init();
    s_mic = bsp_audio_codec_microphone_init();
    esp_codec_dev_sample_info_t f = { .bits_per_sample = 16, .channel = 2, .sample_rate = HZ };
    if (!s_spk || !s_mic || esp_codec_dev_open(s_spk, &f) != ESP_CODEC_DEV_OK || esp_codec_dev_open(s_mic, &f) != ESP_CODEC_DEV_OK) { ESP_LOGE(TAG, "codec no responde"); s_mic = NULL; return; }
    voz_microfono(AJ.mic);
    esp_codec_dev_vol_map_t mapa[] = { { 0, -96 }, { 1, -40 }, { 70, -3.6f }, { 100, -3.6f } };      /* -3.6 = maximo del chip sin recortar */
    esp_codec_dev_set_vol_curve(s_spk, &(esp_codec_dev_vol_curve_t){ .vol_map = mapa, .count = 4 });
    voz_volumen(AJ.vol);
    esp_codec_dev_set_out_mute(s_spk, true);
    xTaskCreatePinnedToCore(oreja, "oreja", 4096, NULL, 8, &s_oreja, 0);
    xTaskCreatePinnedToCore(boca, "boca", 4096, NULL, 8, NULL, 0);
    xTaskCreatePinnedToCore(cartero, "cartero", 4096, NULL, 6, NULL, 0);      /* tambien hace el eco, aun sin red */
    xTaskCreatePinnedToCore(conectar, "conectar", 4096, NULL, 4, NULL, 0);
}
