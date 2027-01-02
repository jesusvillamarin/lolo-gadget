/* Ajustes y su panel: una pagina por ajuste, se cambia deslizando hacia los lados. */
#include "ajustes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "pantalla.h"
#include "red.h"
#include "voz.h"

#define ROSA 0xFF5F8F
#define GRIS 0x9C92B0
#define BOTON 0x2B2438
#define CENTRO (LADO / 2)
#define SALE_A_LOS 20000
static const char *TAG = "ajustes";
ajustes_t AJ = { .ver = 1, .vol = 85, .brillo = 80, .voz = 0, .largo = 0, .mic = 1, .dormir = 2, .boton = 0, .juguete = 0 };
/* El orden de las voces es el mismo de VOCES en src/voz.ts del servidor. */
static const char *VOCES[] = { "Sarah", "Laura", "Jessica", "Lily", "George", "Brian", "Daniel", "Eric" };
static const char *LARGOS[] = { "Cortas", "Normales", "Detalladas" };
static const char *MICS[] = { "Baja", "Media", "Alta" };
static const char *DORMIR[] = { "30 segundos", "1 minuto", "2 minutos", "5 minutos", "Nunca" };
static const char *BOTONES[] = { "Mantener", "Presionar" };
static const char *BOTONES_PIE[] = { "Suelta para enviar", "Presiona otra vez para enviar" };
static const uint32_t DORMIR_MS[] = { 30000, 60000, 120000, 300000, 0 };
#define N(a) ((int)(sizeof(a) / sizeof *(a)))
static const struct { uint8_t *v; int min, max; } CAMPO[] = {
    [AJ_VOLUMEN] = { &AJ.vol, 0, 100 }, [AJ_BRILLO] = { &AJ.brillo, 5, 100 }, [AJ_VOZ] = { &AJ.voz, 0, N(VOCES) - 1 },
    [AJ_LARGO] = { &AJ.largo, 0, N(LARGOS) - 1 }, [AJ_MIC] = { &AJ.mic, 0, N(MICS) - 1 }, [AJ_DORMIR] = { &AJ.dormir, 0, N(DORMIR) - 1 },
    [AJ_BOTON] = { &AJ.boton, 0, N(BOTONES) - 1 }, [AJ_JUGUETE] = { &AJ.juguete, 0, 1 },
};
static uint32_t s_cambio;

static uint32_t ahora(void) { return esp_timer_get_time() / 1000; }
uint32_t ajustes_dormir_ms(void) { return DORMIR_MS[AJ.dormir]; }
int ajustes_leer(ajuste_t a) { return *CAMPO[a].v; }
static int recorta(ajuste_t a, int v) { return v < CAMPO[a].min ? CAMPO[a].min : v > CAMPO[a].max ? CAMPO[a].max : v; }
void ajustes_cargar(void)
{
    nvs_handle_t h; ajustes_t g = AJ; size_t n = sizeof g;      /* lo que no estaba guardado queda de fabrica */
    if (nvs_open("ajustes", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "v1", &g, &n) == ESP_OK && n && g.ver == AJ.ver) AJ = g;
    nvs_close(h);
    for (int i = 0; i < N(CAMPO); i++) *CAMPO[i].v = recorta(i, *CAMPO[i].v);
}
void ajustes_poner(ajuste_t a, int v)
{
    v = recorta(a, v);
    if (*CAMPO[a].v == v) return;
    *CAMPO[a].v = v;
    s_cambio = ahora() | 1;
    if (a == AJ_VOLUMEN) voz_volumen(v);
    else if (a == AJ_BRILLO) pantalla_brillo(v);
    else if (a == AJ_MIC) voz_microfono(v);
}
void ajustes_rato(uint32_t t)
{
    if (!s_cambio || (int32_t)(t - s_cambio) < 1500) return;
    s_cambio = 0;
    nvs_handle_t h;
    if (nvs_open("ajustes", NVS_READWRITE, &h) != ESP_OK) return;
    esp_err_t e = nvs_set_blob(h, "v1", &AJ, sizeof AJ);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "guardado: volumen %d, brillo %d, voz %d, largo %d, mic %d, dormir %d, boton %d, mascota %d (%s)", AJ.vol, AJ.brillo, AJ.voz, AJ.largo, AJ.mic, AJ.dormir, AJ.boton, AJ.juguete, esp_err_to_name(e));
}

/* ---------------------------------------------------------------- panel */
typedef enum { T_RANGO, T_OPCION, T_ACCION, T_ESTADO } tipo_t;
typedef enum { AC_NADA, AC_MEMORIA, AC_WIFI, AC_MASCOTA, AC_PIN, AC_PANEL, AC_FOTO, AC_APAGAR } accion_t;
typedef struct { const char *titulo, *pie; tipo_t tipo; ajuste_t a; const char **op, **detalle; accion_t acc; } pagina_t;
#define RANGO(t, x) { .titulo = t, .pie = "Toca o desliza arriba y abajo", .tipo = T_RANGO, .a = x }
#define OPCION(t, p, x, o) { .titulo = t, .pie = p, .tipo = T_OPCION, .a = x, .op = o }
#define ACCION(t, p, x) { .titulo = t, .pie = p, .tipo = T_ACCION, .acc = x }
static const pagina_t PAG[] = {
    RANGO("Volumen", AJ_VOLUMEN),
    RANGO("Brillo", AJ_BRILLO),
    { .titulo = "Botón para hablar", .pie = "Toca para cambiar", .tipo = T_OPCION, .a = AJ_BOTON, .op = BOTONES, .detalle = BOTONES_PIE },
    OPCION("Voz", "Toca para oír otra", AJ_VOZ, VOCES),
    OPCION("Respuestas", "Toca para cambiar", AJ_LARGO, LARGOS),
    OPCION("Micrófono", "Sensibilidad · toca para cambiar", AJ_MIC, MICS),
    OPCION("Dormir después de", "Toca para cambiar", AJ_DORMIR, DORMIR),
    ACCION("Modo mascota", "Un juguete, sin internet", AC_MASCOTA),
    ACCION("PIN de papá", "Para salir del modo mascota", AC_PIN),
    ACCION("Panel de papá", "Límites y mensajes, en tu celular", AC_PANEL),
    ACCION("Tomar fotos", "Lolo dispara tu cámara", AC_FOTO),
    ACCION("Memoria", "Olvidar lo que hablamos", AC_MEMORIA),
    ACCION("Wi-Fi", "Agregar mi celular u otra red", AC_WIFI),
    { .titulo = "Estado", .tipo = T_ESTADO },
    ACCION("Apagar", "Enciende con el botón de arriba", AC_APAGAR),
};
static int s_pag, s_hecho;                   /* s_hecho: 1 = pidiendo borrar, 2 = borrada, 3 = fallo */
static float s_off;
static bool s_sucio, s_tocaba;
static uint32_t s_toque, s_muestra, s_pidio;
static int s_carga;                          /* avance de "mantener presionado", en grados */

static void dibujar(int p, int cx)
{
    const pagina_t *g = &PAG[p];
    char b[48];
    lienzo_texto(cx, 100, g->titulo, fuente_titulo(), 0xFFFFFF, 0);
    if (g->tipo == T_RANGO) {
        snprintf(b, sizeof b, "%d%%", ajustes_leer(g->a));
        lienzo_texto(cx, 218, b, fuente_grande(), 0xFFFFFF, 0);
        lienzo_disco(cx - 158, 218, 36, BOTON); lienzo_barra(cx - 158 - 13, 216, 26, 5, 0xFFFFFF);
        lienzo_disco(cx + 158, 218, 36, BOTON); lienzo_barra(cx + 158 - 13, 216, 26, 5, 0xFFFFFF); lienzo_barra(cx + 156, 205, 5, 26, 0xFFFFFF);
        lienzo_texto(cx, 312, g->pie, fuente_texto(), GRIS, 0);
    } else if (g->tipo == T_OPCION) {
        int v = ajustes_leer(g->a), n = CAMPO[g->a].max + 1;
        lienzo_texto(cx, 210, g->op[v], fuente_titulo(), ROSA, 0);
        for (int i = 0; i < n; i++) lienzo_disco(cx + (i * 2 - n + 1) * 10, 258, i == v ? 6 : 4, i == v ? ROSA : 0x4A4258);
        if (g->detalle) lienzo_texto(cx, 296, g->detalle[v], fuente_texto(), 0xFFFFFF, 0);
        lienzo_texto(cx, g->detalle ? 334 : 312, g->pie, fuente_texto(), GRIS, 0);
    } else if (g->tipo == T_ACCION) {
        lienzo_texto(cx, 190, g->pie, fuente_texto(), 0xFFFFFF, 0);
        const char *s = "Mantén presionado";
        if (g->acc == AC_MEMORIA && s_hecho) s = s_hecho == 1 ? "Borrando" : s_hecho == 2 ? "Memoria borrada" : "Sin conexión";
        lienzo_disco(cx - 112, 262, 31, BOTON); lienzo_disco(cx + 112, 262, 31, BOTON); lienzo_barra(cx - 112, 231, 225, 63, BOTON);
        lienzo_texto(cx, 262, s, fuente_texto(), 0xFFFFFF, BOTON);
        if (g->acc == AC_WIFI) {
            char r[33]; int k = 0;
            red_nombre(r, sizeof r);
            for (int i = 0; r[i]; i++) if ((r[i] & 0xC0) != 0x80 && ++k > 20) { strcpy(r + i, i < 30 ? "..." : ""); break; }
            lienzo_texto(cx, 326, r[0] ? r : "Sin conexión", fuente_texto(), GRIS, 0);
        }
    } else {
        int rssi = 0, bat = lolo_bateria(), y = 176;
        bool w = red_estado() == RED_LISTA && esp_wifi_sta_get_rssi(&rssi) == ESP_OK;
        if (bat >= 0) snprintf(b, sizeof b, lolo_cargando() ? "Batería: %d%% · cargando" : "Batería: %d%%", bat); else strcpy(b, "Sin batería");
        lienzo_texto(cx, y, b, fuente_texto(), 0xFFFFFF, 0);
        if (w) snprintf(b, sizeof b, "Señal Wi-Fi: %s", rssi > -60 ? "muy buena" : rssi > -70 ? "buena" : rssi > -78 ? "regular" : "débil"); else strcpy(b, "Sin Wi-Fi");
        lienzo_texto(cx, y + 42, b, fuente_texto(), w && rssi <= -78 ? 0xFFC25C : 0xFFFFFF, 0);
        lienzo_texto(cx, y + 84, voz_conectada() ? "Servidor: conectado" : "Servidor: sin conexión", fuente_texto(), voz_conectada() ? 0xFFFFFF : 0xFFC25C, 0);
        lienzo_texto(cx, y + 126, "Versión " VERSION, fuente_texto(), GRIS, 0);
    }
}
static void pintar(void)
{
    lienzo_borrar();
    int o = (int)s_off, n = N(PAG);
    dibujar(s_pag, CENTRO + o);
    if (o > 0) dibujar((s_pag + n - 1) % n, CENTRO + o - LADO);
    if (o < 0) dibujar((s_pag + 1) % n, CENTRO + o + LADO);
    for (int i = 0; i < n; i++) lienzo_disco(CENTRO + (i * 2 - n + 1) * 9, 368, i == s_pag ? 5 : 3, i == s_pag ? 0xFFFFFF : 0x5A5268);
    lienzo_texto(CENTRO, 412, "Listo", fuente_texto(), 0x6FD3FF, 0);
    if (o) {}
    else if (PAG[s_pag].tipo == T_RANGO) lienzo_anillo(225, 270 * ajustes_leer(PAG[s_pag].a) / 100, ROSA, 270, BOTON);
    else if (s_carga) lienzo_anillo(0, s_carga, ROSA, 360, BOTON);
    lienzo_enviar();
}
static void cambiar(int d)
{
    const pagina_t *g = &PAG[s_pag];
    if (g->tipo == T_RANGO) ajustes_poner(g->a, ajustes_leer(g->a) + d * 5);
    else if (g->tipo == T_OPCION) {
        int n = CAMPO[g->a].max + 1;
        ajustes_poner(g->a, (ajustes_leer(g->a) + d + n) % n);
        if (g->a == AJ_VOZ) s_muestra = ahora() | 1;
    }
    s_sucio = true;
}
static pide_t s_pide;
pide_t panel_pide(void) { pide_t p = s_pide; s_pide = PIDE_NADA; return p; }
static void ejecutar(accion_t a, uint32_t t)
{
    if (a == AC_MEMORIA) { s_hecho = voz_pedir("{\"t\":\"olvidar\"}") ? 1 : 3; s_pidio = t; }
    else if (a == AC_WIFI && red_pagina_abrir()) return;      /* main.c muestra el codigo */
    else if (a == AC_WIFI) { pantalla_limpiar(); pantalla_texto(CENTRO, "Abriendo Wi-Fi", fuente_texto(), 0xFFFFFF); vTaskDelay(pdMS_TO_TICKS(600)); red_agregar(); }
    else if (a == AC_MASCOTA) s_pide = PIDE_MASCOTA;
    else if (a == AC_PIN) s_pide = PIDE_PIN;
    else if (a == AC_PANEL) s_pide = PIDE_PANEL;
    else if (a == AC_FOTO) s_pide = PIDE_FOTO;
    else if (a == AC_APAGAR) lolo_apagar();
    s_sucio = true;
}
void panel_abrir(uint32_t t)
{
    ESP_LOGI(TAG, "panel abierto");
    s_pide = PIDE_NADA; s_pag = 0; s_off = 0; s_carga = 0; s_hecho = 0; s_muestra = 0; s_toque = t; s_tocaba = false; s_sucio = true;
}
bool panel_rato(uint32_t t, bool toca, int x, int y)
{
    static bool hecho; static int x0, y0, v0, eje; static uint32_t t0, rep;
    const pagina_t *g = &PAG[s_pag];
    int n = N(PAG);
    if (toca && !s_tocaba) { x0 = x; y0 = y; eje = 0; t0 = rep = t; hecho = false; v0 = g->tipo == T_RANGO ? ajustes_leer(g->a) : 0; }
    if (toca) {
        s_toque = t;
        int dx = x - x0, dy = y - y0;
        if (!eje && !hecho && (abs(dx) > 18 || abs(dy) > 18)) { eje = abs(dx) > abs(dy) ? 1 : 2; s_sucio |= s_carga > 0; s_carga = 0; }
        if (eje == 1) { s_off = dx; s_sucio = true; }
        else if (eje == 2 && g->tipo == T_RANGO) { int v = recorta(g->a, v0 - dy * 2 / 5); if (v != ajustes_leer(g->a)) { ajustes_poner(g->a, v); s_sucio = true; } }
        else if (!eje && g->tipo == T_RANGO && t - t0 > 450 && t - rep > 130 && y0 < 340 && abs(x0 - CENTRO) > 100) { rep = t; hecho = true; cambiar(x0 > CENTRO ? 1 : -1); }
        else if (!eje && !hecho && g->tipo == T_ACCION && y0 > 130 && y0 < 340 && t - t0 > 200) {
            s_carga = (t - t0 - 200) * 360 / 1300; s_sucio = true;
            if (s_carga >= 360) { s_carga = 0; hecho = true; ejecutar(g->acc, t); }
        }
    } else if (s_tocaba) {
        if (g->tipo == T_RANGO && g->a == AJ_VOLUMEN && ajustes_leer(g->a) != v0) voz_tono();
        if (s_carga) { s_carga = 0; s_sucio = true; }
        if (eje == 1) {
            bool rapido = t - t0 < 350 && abs((int)s_off) > 35;
            if (s_off > 110 || (rapido && s_off > 0)) { s_pag = (s_pag + n - 1) % n; s_off -= LADO; s_hecho = 0; }
            else if (s_off < -110 || (rapido && s_off < 0)) { s_pag = (s_pag + 1) % n; s_off += LADO; s_hecho = 0; }
        } else if (!eje && !hecho && t - t0 < 700) {
            if (y0 > 384) { s_tocaba = false; return false; }
            if (y0 > 130 && y0 < 340) {
                if (g->tipo == T_RANGO && abs(x0 - CENTRO) > 100) { cambiar(x0 > CENTRO ? 1 : -1); if (g->a == AJ_VOLUMEN) voz_tono(); }
                else if (g->tipo == T_OPCION) cambiar(x0 < 140 ? -1 : 1);
            }
        }
    }
    static int pag_antes; if (pag_antes != s_pag) { pag_antes = s_pag; ESP_LOGI(TAG, "pagina %s", PAG[s_pag].titulo); }
    s_tocaba = toca;
    if (!toca && s_off != 0) { s_off *= 0.55f; if (s_off > -3 && s_off < 3) s_off = 0; s_sucio = true; }
    if (s_muestra && t - s_muestra > 600 && !toca) { s_muestra = 0; voz_muestra(); }
    if (s_hecho == 1) { if (voz_olvido()) { s_hecho = 2; s_sucio = true; } else if (t - s_pidio > 8000) { s_hecho = 3; s_sucio = true; } }
    static uint32_t refresco;
    if (g->tipo == T_ESTADO && t - refresco > 2000) { refresco = t; s_sucio = true; }
    if (voz_estado() != VOZ_NADA) s_toque = t;
    if (t - s_toque > SALE_A_LOS) return false;
    if (s_sucio) { s_sucio = false; pintar(); }
    return true;
}
void panel_volcar(void)
{
    for (s_pag = 0; s_pag < N(PAG); s_pag++) { s_carga = PAG[s_pag].acc == AC_WIFI ? 200 : 0; pintar(); lienzo_volcar(PAG[s_pag].titulo); }
    s_pag = 1; s_off = -150; pintar(); lienzo_volcar("deslizando"); s_off = 0; s_pag = 0; s_carga = 0;
}
