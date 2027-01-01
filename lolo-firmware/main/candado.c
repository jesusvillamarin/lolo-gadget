/* Candado de papa: un PIN de cuatro digitos en un teclado redondo. El PIN nunca se escribe en el registro. */
#include "candado.h"
#include "esp_log.h"
#include "iconos.h"
#include "nvs.h"
#include "pantalla.h"
#include "voz.h"

#define ROSA 0xFF5F8F
#define ROJO 0xFF6A6A
#define BOTON 0x2B2438
#define CLARO 0x4A4258
#define CENTRO (LADO / 2)
#define DIGITOS 4
#define INTENTOS 3
#define RADIO 31
#define ALCANCE 42                           /* lo mas lejos del centro de una tecla que todavia cuenta */
#define BRILLA_MS 120
#define LLENO_MS 150
#define MENSAJE_MS 900
#define ESPERA_MS 1500
#define BLOQUEO_MS 30000
#define SALE_A_LOS 15000
enum { K_CERRAR = 9, K_CERO, K_BORRAR, K_TOTAL };      /* de 0 a 8 son los digitos del 1 al 9 */
enum { P_SIN_LEER = -3, P_FALLO, P_NO_HAY };           /* de 0 en adelante es el PIN */
typedef enum { E_CERRADO, E_TECLAS, E_LLENO, E_MENSAJE, E_ESPERA } estado_t;
static const char *TAG = "candado";
static const nota_t CLIC[] = { { 660, 40 } };
static const nota_t MAL[] = { { 440, 120 }, { 294, 200 } };
static const nota_t BIEN[] = { { 660, 90 }, { 988, 160 } };
#define SUENA(m) voz_melodia(m, (int)(sizeof(m) / sizeof *(m)))

static int s_pin = P_SIN_LEER;
static estado_t s_est;
static bool s_crear, s_repite, s_sucio, s_tocaba, s_bloqueado;
static int s_n, s_val, s_primero, s_fallos, s_res;     /* s_res: lo que se devuelve al quitar el mensaje */
static int s_tecla = -1;                     /* la que brilla por recien presionada */
static uint32_t s_desde, s_toque, s_presion, s_bloqueo;
static const char *s_titulo = "";

static int32_t van(uint32_t t, uint32_t desde) { return (int32_t)(t - desde); }

/* ---------------------------------------------------------------- memoria */
static int leer(void)
{
    if (s_pin >= P_NO_HAY) return s_pin;
    nvs_handle_t h; uint16_t v = 0;
    esp_err_t e = nvs_open("candado", NVS_READONLY, &h);
    if (e == ESP_OK) { e = nvs_get_u16(h, "pin", &v); nvs_close(h); }
    if (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) return s_pin = v >= 1 && v <= 10000 ? v - 1 : P_NO_HAY;
    ESP_LOGW(TAG, "no se pudo leer: %s", esp_err_to_name(e));
    return P_FALLO;                          /* sin guardar en s_pin: la proxima vez se intenta de nuevo */
}
static bool guardar(int pin)
{
    nvs_handle_t h;
    esp_err_t e = nvs_open("candado", NVS_READWRITE, &h);
    if (e == ESP_OK) {
        e = nvs_set_u16(h, "pin", (uint16_t)(pin + 1));
        if (e == ESP_OK) e = nvs_commit(h);
        nvs_close(h);
    }
    s_pin = e == ESP_OK ? pin : P_SIN_LEER;
    if (e != ESP_OK) ESP_LOGW(TAG, "no se pudo guardar: %s", esp_err_to_name(e));
    return e == ESP_OK;
}
bool candado_hay(void) { return leer() != P_NO_HAY; }

/* ---------------------------------------------------------------- dibujo */
static int tecla_x(int k) { return 138 + k % 3 * 95; }
static int tecla_y(int k) { return 162 + k / 3 * 70; }
static void pintar(void)
{
    bool mal = s_est == E_MENSAJE;
    lienzo_borrar();
    if (s_est == E_ESPERA) { lienzo_texto(CENTRO, CENTRO, s_titulo, fuente_texto(), 0xFFFFFF, 0); lienzo_enviar(); return; }
    lienzo_texto(CENTRO, 62, s_titulo, fuente_texto(), mal ? ROJO : 0xFFFFFF, 0);
    for (int i = 0; i < DIGITOS; i++) lienzo_disco(CENTRO + (i * 2 - DIGITOS + 1) * 15, 104, 8, mal ? ROJO : i < s_n ? ROSA : CLARO);
    for (int k = 0; k < K_TOTAL; k++) {
        int x = tecla_x(k), y = tecla_y(k);
        uint32_t fondo = k == s_tecla ? CLARO : BOTON;
        lienzo_disco(x, y, RADIO, fondo);
        if (k == K_CERRAR) lienzo_icono(x, y, &I_CERRAR, 100, 255);
        else if (k == K_BORRAR) lienzo_icono(x, y, &I_BORRAR, 100, 255);
        else { char b[2] = { k == K_CERO ? '0' : (char)('1' + k), 0 }; lienzo_texto(x, y, b, fuente_titulo(), 0xFFFFFF, fondo); }
    }
    lienzo_enviar();
}

/* ---------------------------------------------------------------- teclado */
static void pedir(bool repite)
{
    s_est = E_TECLAS; s_repite = repite; s_n = s_val = 0; s_sucio = true;
    s_titulo = !s_crear ? "PIN de papá" : repite ? "Repite el PIN" : "Crea tu PIN";
}
static void mensaje(uint32_t t, const char *s, int res)
{
    s_est = E_MENSAJE; s_titulo = s; s_res = res; s_desde = t; s_sucio = true;
    SUENA(MAL);
}
static int cerrar(int res)
{
    s_est = E_CERRADO; s_n = s_val = s_primero = 0; s_tecla = -1;
    return res;
}
static int tecla_en(int x, int y)
{
    int mejor = -1, d = ALCANCE * ALCANCE + 1;
    for (int k = 0; k < K_TOTAL; k++) {
        int dx = x - tecla_x(k), dy = y - tecla_y(k), e = dx * dx + dy * dy;
        if (e < d) { d = e; mejor = k; }
    }
    return mejor;
}
/* Ya estan los cuatro digitos: 0 = sigue, lo demas como candado_rato. */
static int revisar(uint32_t t)
{
    if (s_crear && !s_repite) { s_primero = s_val; pedir(true); return 0; }
    if (s_crear) {
        if (s_val != s_primero) { mensaje(t, "No coincide", 0); return 0; }
        if (!guardar(s_val)) { SUENA(MAL); return cerrar(-1); }
        s_fallos = 0; s_bloqueado = false;
    } else if (s_val != leer()) {
        bool fin = ++s_fallos >= INTENTOS;
        if (fin) { s_fallos = 0; s_bloqueado = true; s_bloqueo = t; ESP_LOGW(TAG, "%d intentos fallidos: bloqueado", INTENTOS); }
        mensaje(t, "PIN incorrecto", fin ? -1 : 0);
        return 0;
    } else s_fallos = 0;
    SUENA(BIEN);
    return cerrar(1);
}
void candado_abrir(uint32_t t, int que)
{
    if (s_bloqueado && (van(t, s_bloqueo) >= BLOQUEO_MS || van(t, s_bloqueo) < 0)) s_bloqueado = false;
    s_crear = que == 1; s_primero = 0; s_tecla = -1; s_toque = s_desde = t;
    s_tocaba = true;                         /* un dedo que ya estaba puesto no cuenta hasta que se levante */
    pedir(false);
    if (s_bloqueado && !s_crear) { s_est = E_ESPERA; s_titulo = "Espera un momento"; }
}
int candado_rato(uint32_t t, bool toca, int x, int y)
{
    bool baja = toca && !s_tocaba;
    s_tocaba = toca;
    if (s_est == E_CERRADO) return -1;
    if (toca) s_toque = t;
    if (s_tecla >= 0 && van(t, s_presion) >= BRILLA_MS) { s_tecla = -1; s_sucio = true; }
    if (s_est == E_ESPERA) { if (van(t, s_desde) >= ESPERA_MS) return cerrar(-1); }
    else if (s_est == E_MENSAJE) {
        if (van(t, s_desde) >= MENSAJE_MS) { if (s_res) return cerrar(s_res); s_toque = t; pedir(false); }
    } else if (s_est == E_LLENO) {
        if (van(t, s_desde) >= LLENO_MS) { int r = revisar(t); if (r) return r; }
    } else {
        int k = baja ? tecla_en(x, y) : -1;
        if (k >= 0) {
            SUENA(CLIC);
            if (k == K_CERRAR) return cerrar(-1);
            s_tecla = k; s_presion = t; s_sucio = true;
            if (k == K_BORRAR) { if (s_n) { s_n--; s_val /= 10; } }
            else {
                s_val = s_val * 10 + (k == K_CERO ? 0 : k + 1);
                if (++s_n == DIGITOS) { s_est = E_LLENO; s_desde = t; }
            }
        } else if (van(t, s_toque) >= SALE_A_LOS) return cerrar(-1);
    }
    if (s_sucio) { s_sucio = false; pintar(); }
    return 0;
}
void candado_volcar(void)
{
    s_tecla = -1;
    s_crear = true; pedir(false); pintar(); lienzo_volcar("candado crear");
    s_crear = false; pedir(false); s_n = 2; s_tecla = 4; pintar(); lienzo_volcar("candado pedir");
    s_tecla = -1; s_est = E_MENSAJE; s_titulo = "PIN incorrecto"; pintar(); lienzo_volcar("candado error");
    cerrar(0);
}
