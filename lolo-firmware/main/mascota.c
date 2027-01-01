/* Lolo como mascota para jugar: comer, mimos, burbujas, siesta y repetir lo que oye. */
#include "mascota.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "nvs.h"
#include "ajustes.h"
#include "iconos.h"
#include "movimiento.h"
#include "pantalla.h"
#include "voz.h"

static const char *TAG = "mascota";
#define CENTRO (LADO / 2)
#define FONDO 0x2B2438
#define N(a) ((int)(sizeof(a) / sizeof *(a)))
#define BOCA_Y 348
#define META 12                              /* burbujas para ganar */
typedef enum { C_COMIDA, C_ANIMO, C_SUENO, C_TOTAL } cosa_t;
typedef enum { X_NADA, X_COME, X_NO, X_MIMO, X_RISA, X_MAREO, X_SIESTA, X_OYE, X_REPITE, X_JUEGO, X_GANA } accion_t;
static const struct { int x, y, r, ini, total; uint32_t rgb, fondo; const icono_t *ic; } B[C_TOTAL] = {
    [C_COMIDA] = { 70, 233, 34, 220, 100, 0xFF4B5C, 0x3A1A24, &I_MANZANA },
    [C_ANIMO] = { 396, 233, 34, 40, 100, 0xFFD23A, 0x3A3018, &I_PELOTA },
    [C_SUENO] = { 233, 412, 27, 150, 60, 0x8FB4FF, 0x1E2A44, &I_LUNA },
};
static struct { uint8_t ver; float v[C_TOTAL]; int64_t hora; } D = { 1, { 80, 80, 80 }, 0 };
static accion_t s_x;
static uint32_t s_t0, s_cambio, s_guardo, s_mimo, s_saludo;
static bool s_todo = true, s_ausente = true;
static int s_lleno[C_TOTAL], s_bocado;
static struct { int x, y; uint32_t t; } s_co[6];    /* corazones */

#define TOCAR(a) voz_melodia(a, N(a))
static const nota_t HOLA[] = { { 659, 110 }, { 784, 110 }, { 1047, 200 } }, NOP[] = { { 330, 130 }, { 262, 200 } }, RISITA[] = { { 988, 70 }, { 1175, 70 }, { 988, 70 }, { 1319, 130 } },
    MORDISCO[] = { { -2600, 60 }, { 0, 30 }, { -3800, 90 } }, RICO[] = { { 784, 90 }, { 988, 90 }, { 1175, 180 } }, RONRON[] = { { -260, 260 } }, MAREADA[] = { { 1047, 110 }, { 880, 110 }, { 740, 110 }, { 622, 110 }, { 523, 200 } },
    FIESTA[] = { { 523, 120 }, { 659, 120 }, { 784, 120 }, { 1047, 240 }, { 784, 120 }, { 1047, 420 } },
    CUNA[] = { { 659, 420 }, { 659, 420 }, { 784, 840 }, { 659, 420 }, { 659, 420 }, { 784, 840 }, { 659, 420 }, { 784, 420 }, { 1047, 700 }, { 988, 560 }, { 880, 560 }, { 784, 1000 } };
static const int16_t ESCALA[META] = { 523, 587, 659, 698, 784, 880, 988, 1047, 1175, 1319, 1397, 1568 };

/* ------------------------------------------------------------- cuidados */
static uint32_t ahora(void) { return esp_timer_get_time() / 1000; }
static float limita(float v, float min) { return v < min ? min : v > 100 ? 100 : v; }
static int64_t reloj(void) { time_t s = time(NULL); return s > 1700000000 ? s : 0; }
void mascota_guardar(void)
{
    nvs_handle_t h;
    s_cambio = 0;
    D.hora = reloj();
    if (nvs_open("mascota", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, "v1", &D, sizeof D) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}
void mascota_cargar(void)
{
    nvs_handle_t h; size_t n = sizeof D; __typeof__(D) g;
    if (nvs_open("mascota", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "v1", &g, &n) == ESP_OK && n == sizeof D && g.ver == D.ver) D = g;
    nvs_close(h);
    for (int i = 0; i < C_TOTAL; i++) D.v[i] = isfinite(D.v[i]) ? limita(D.v[i], 10) : 80;
}
static void sumar(cosa_t c, float n) { D.v[c] = limita(D.v[c] + n, 10); if (!s_cambio) s_cambio = s_guardo | 1; }
/* Horas despierta y dormida que pasaron. */
static void pasar(float horas, bool dormida, float min)
{
    static const float POR_HORA[2][C_TOTAL] = { { -12, -16, -9 }, { -5, -4, 300 } };      /* veinte minutos de siesta la recargan */
    for (int i = 0; i < C_TOTAL; i++) { float d = horas * POR_HORA[dormida][i]; if (d > 0 || D.v[i] > min) D.v[i] = limita(D.v[i] + d, min); }
}
void mascota_tiempo(uint32_t t, bool dormida)
{
    static uint32_t ult; static bool ya;
    if (!ya) { ya = true; ult = s_guardo = t; }
    if (t - ult >= 1000) { pasar((t - ult) / 3600000.f, dormida || s_x == X_SIESTA, 10); ult = t; }
    if (s_ausente && reloj()) {              /* lo que paso mientras estuvo apagada, una sola vez y sin castigar */
        s_ausente = false;
        float horas = D.hora ? (reloj() - D.hora) / 3600.f - t / 3600000.f : 0;
        if (horas > .02f) { ESP_LOGI(TAG, "estuvo apagada %.1f horas", horas); pasar(horas > 72 ? 72 : horas, true, 25); }
    }
    if (t - s_guardo > (s_cambio ? 20000 : 600000)) { s_guardo = t; mascota_guardar(); }
}

/* --------------------------------------------------------------- dibujo */
static void corazon(uint32_t t, int x, int y)
{
    int k = 0;
    for (int i = 1; i < N(s_co); i++) if (!s_co[i].t || (s_co[k].t && t - s_co[i].t > t - s_co[k].t)) k = i;
    s_co[k].x = x < 150 ? 150 : x > 316 ? 316 : x; s_co[k].y = y < 110 ? 110 : y; s_co[k].t = t | 1;
}
static void empezar(accion_t x, uint32_t t) { if (x != s_x) ESP_LOGI(TAG, "accion %d -> %d", s_x, x); if (s_x == X_JUEGO) s_todo = true; s_x = x; s_t0 = t; }
static void orilla(bool ya)
{
    tramo_t a[C_TOTAL]; bool cambia = ya;
    for (int i = 0; i < C_TOTAL; i++) {
        int l = lroundf(D.v[i] * B[i].total / 100);
        if (abs(l - s_lleno[i]) >= 2 || (l != s_lleno[i] && ya)) { s_lleno[i] = l; cambia = true; }
        a[i] = (tramo_t){ B[i].ini, B[i].total, s_lleno[i], B[i].rgb, B[i].fondo };
    }
    if (cambia) pantalla_tramos(a, C_TOTAL);
}
static void botones(uint32_t t, bool ya)
{
    static uint32_t tp; static bool latia[C_TOTAL];
    bool turno = t - tp > 90;
    if (turno) tp = t;
    for (int i = 0; i < C_TOTAL; i++) {
        bool late = D.v[i] < 30 && s_x == X_NADA;
        if (ya || (late && turno) || (!late && latia[i])) pantalla_boton(B[i].x, B[i].y, B[i].r, B[i].fondo, B[i].ic, late ? 100 + 14 * sinf(t / 160.f) : 100);
        latia[i] = late;
    }
}
static void bateria(uint32_t t, bool ya)
{
    static uint32_t tb; static int antes = -2;
    if (!ya && t - tb < 30000) return;
    tb = t;
    int b = lolo_bateria(); bool baja = b >= 0 && b <= 15 && !lolo_cargando();
    if (!baja) b = -1;
    if (b == antes && !ya) return;
    antes = b;
    char s[24] = "";
    if (baja) snprintf(s, sizeof s, "Batería %d%%", b);
    if (baja || !ya) pantalla_texto(48, s, fuente_texto(), 0xFF6A6A);
}

/* ------------------------------------------------------------- burbujas */
static struct { float x, y, v, f; int r, c; uint32_t pop; } s_b[5];
static int s_puntos;
static uint32_t s_toco;
static void nacer(int i, float y)
{
    s_b[i].r = 36 + esp_random() % 13; s_b[i].x = 100 + i * 66 + (int)(esp_random() % 30) - 15; s_b[i].y = y;
    s_b[i].v = 42 + esp_random() % 34; s_b[i].f = esp_random() % 628 / 100.f; s_b[i].c = esp_random() % 5; s_b[i].pop = 0;
}
static void jugar(uint32_t t) { empezar(X_JUEGO, t); s_puntos = 0; s_toco = t; for (int i = 0; i < N(s_b); i++) nacer(i, LADO + 20 + i * 2 % 5 * 60); TOCAR(HOLA); }
static void burbujas(uint32_t t, bool baja, int x, int y)
{
    static const uint32_t C[5] = { 0xFF5F8F, 0x6FD3FF, 0xFFD23A, 0x7EE08A, 0xB58CFF };
    static uint32_t antes;
    float dt = (t - antes) / 1000.f; if (dt > .1f) dt = .04f; antes = t;
    if (baja) {
        int k = -1, mejor = 0; s_toco = t;
        for (int i = 0; i < N(s_b); i++) {
            int dx = x - s_b[i].x, dy = y - s_b[i].y, d = dx * dx + dy * dy, r = s_b[i].r + 22;
            if (!s_b[i].pop && d < r * r && (k < 0 || d < mejor)) { k = i; mejor = d; }
        }
        if (k >= 0) {
            static nota_t n[1];
            s_b[k].pop = t | 1; n[0] = (nota_t){ ESCALA[s_puntos % META], 150 }; TOCAR(n);
            if (++s_puntos >= META) { empezar(X_GANA, t); sumar(C_ANIMO, 30); sumar(C_SUENO, -4); return; }
        }
    }
    if (t - s_toco > 25000) { empezar(X_NADA, t); return; }
    lienzo_borrar();
    for (int i = 0; i < N(s_b); i++) {
        if (s_b[i].pop) {
            int e = t - s_b[i].pop;
            if (e > 320) nacer(i, LADO + 50); else lienzo_icono(s_b[i].x, s_b[i].y, &I_ESTRELLA, 90 + e / 3, 255 - e * 255 / 320);
            continue;
        }
        s_b[i].y -= s_b[i].v * dt;
        if (s_b[i].y < -60) nacer(i, LADO + 50);
        int cx = s_b[i].x + 12 * sinf(t / 600.f + s_b[i].f), cy = s_b[i].y, r = s_b[i].r;
        lienzo_disco(cx, cy, r, C[s_b[i].c]); lienzo_disco(cx - r * 35 / 100, cy - r * 38 / 100, r / 5, 0xFFFFFF);
    }
    lienzo_anillo(0, 360 * s_puntos / META, 0xFFD23A, 360, FONDO);
    lienzo_enviar();
}

/* --------------------------------------------------------------- manejo */
void mascota_abrir(uint32_t t)
{
    s_x = X_NADA; s_t0 = t; s_todo = true; s_bocado = 0; memset(s_co, 0, sizeof s_co); pantalla_adornos(NULL, 0);
    if (!s_saludo || t - s_saludo > 30000) s_saludo = (t + 250) | 1;      /* cuando el altavoz ya desperto */
}
bool mascota_ocupada(void) { return s_x == X_COME || s_x == X_JUEGO || s_x == X_OYE || s_x == X_REPITE || s_x == X_GANA || s_x == X_SIESTA; }
bool mascota_atras(void) { if (s_x != X_JUEGO) return false; empezar(X_NADA, ahora()); return true; }
void mascota_callar(void) { if (s_x == X_OYE || s_x == X_REPITE) { voz_cancelar(); s_x = X_NADA; } }
void mascota_hablar(bool si)
{
    if (si && s_x != X_JUEGO) { voz_cancelar(); if (voz_eco()) empezar(X_OYE, ahora()); }
    else if (!si && s_x == X_OYE) { voz_soltar(); empezar(X_REPITE, ahora()); sumar(C_ANIMO, 2); }
}
void mascota_agitada(void) { if (s_x == X_JUEGO || s_x == X_OYE || s_x == X_REPITE) return; empezar(X_MAREO, ahora()); s_mimo = 0; sumar(C_ANIMO, 3); TOCAR(MAREADA); }
static void dedo(uint32_t t, bool toca, int x, int y)
{
    static bool antes, cara; static int ux, uy, corre, n; static uint32_t tt;
    bool baja = toca && !antes, libre = s_x == X_NADA || s_x == X_MIMO || s_x == X_RISA || s_x == X_NO || s_x == X_GANA;
    if (s_x == X_SIESTA && baja) { empezar(X_NADA, t); TOCAR(HOLA); }
    else if (baja) {
        tt = t; ux = x; uy = y; corre = n = 0; cara = libre && abs(x - CENTRO) < 112 && y > 66 && y < 372;
        for (int i = 0; libre && !cara && i < C_TOTAL; i++) {
            int dx = x - B[i].x, dy = y - B[i].y;
            if (dx * dx + dy * dy > 62 * 62) continue;
            if (i == C_COMIDA) { if (D.v[i] > 94) { empezar(X_NO, t); TOCAR(NOP); } else { empezar(X_COME, t); s_bocado = 0; } }
            else if (i == C_ANIMO) jugar(t);
            else { empezar(X_SIESTA, t); TOCAR(CUNA); }
            break;
        }
    } else if (toca && cara && libre) {
        corre += abs(x - ux) + abs(y - uy); ux = x; uy = y;
        if (corre > 80) {
            corre = 0; s_mimo = t; sumar(C_ANIMO, 1.5f); corazon(t, x, y - 20);
            if (s_x != X_MIMO) empezar(X_MIMO, t);
            if (n++ % 3 == 0) TOCAR(RONRON);
        }
    } else if (!toca && antes && cara && libre && s_x != X_MIMO && t - tt < 600) { empezar(X_RISA, t); sumar(C_ANIMO, 1); corazon(t, CENTRO + 50, 170); TOCAR(RISITA); }
    antes = toca;
}
bool mascota_rato(uint32_t t, bool toca, int x, int y)
{
    static bool antes;
    bool baja = toca && !antes; antes = toca;
    uint32_t en = t - s_t0;
    if (s_x == X_JUEGO) {
        burbujas(t, baja, x, y);
        if (s_x == X_GANA) TOCAR(FIESTA);
        return false;
    }
    dedo(t, toca, x, y);
    if (s_x == X_JUEGO) return false;
    en = t - s_t0;
    if (s_saludo && (int32_t)(t - s_saludo) >= 0 && t - s_saludo < 1000 && s_x == X_NADA) { TOCAR(HOLA); s_saludo = (t - 1000) | 1; }
    if (s_x == X_COME) {
        int b = en < 900 ? 0 : en < 1600 ? 1 : en < 2300 ? 2 : 3;
        if (b > s_bocado) { s_bocado = b; TOCAR(MORDISCO); }
        if (en > 3000) { sumar(C_COMIDA, 25); empezar(X_RISA, t); corazon(t, CENTRO + 40, 170); TOCAR(RICO); }
    }
    else if (s_x == X_NO && en > 900) empezar(X_NADA, t);
    else if (s_x == X_MIMO && t - s_mimo > 1200) empezar(X_NADA, t);
    else if (s_x == X_RISA && en > 1500) empezar(X_NADA, t);
    else if (s_x == X_MAREO) { if (mov_sacudiendo() && en < 6000) s_mimo = en; if (en > s_mimo + 2200) empezar(X_NADA, t); }
    else if (s_x == X_GANA && en > 3000) empezar(X_NADA, t);
    else if (s_x == X_OYE && en > 12000) mascota_hablar(false);
    else if (s_x == X_REPITE && voz_estado() == VOZ_NADA) empezar(X_NADA, t);
    else if (s_x == X_SIESTA && en > 9000) { empezar(X_NADA, t); return true; }
    en = t - s_t0;

    bool ya = s_todo;
    if (ya) { s_todo = false; pantalla_limpiar(); }
    orilla(ya); botones(t, ya); bateria(t, ya);

    adorno_t a[10]; int n = 0;
    if (s_x == X_COME && s_bocado < 3) {
        static const icono_t *const P[] = { &I_MANZANA, &I_MANZANA1, &I_MANZANA2 };
        float k = en > 500 ? 1 : en / 500.f;
        a[n++] = (adorno_t){ 150 + (CENTRO - 150) * k, 250 + (BOCA_Y - 250) * k, 100, 255, P[s_bocado] };
    }
    for (int i = 0; i < N(s_co); i++) if (s_co[i].t) {
        int e = t - s_co[i].t;
        if (e > 1300) s_co[i].t = 0;
        else a[n++] = (adorno_t){ s_co[i].x + 8 * sinf(e / 180.f), s_co[i].y - e / 22, e < 200 ? 50 + e / 4 : 100, e < 800 ? 255 : 255 - (e - 800) * 255 / 500, &I_CORAZON };
    }
    if (s_x == X_GANA) for (int i = 0; i < 3; i++) a[n++] = (adorno_t){ 160 + i * 73, 120 + 22 * sinf(en / 170.f + i * 2), 90 + 15 * sinf(en / 120.f + i), 255, &I_ESTRELLA };
    pantalla_adornos(a, n);

    static const anim_t A[] = { [X_NADA] = A_REPOSO, [X_COME] = A_COME, [X_MIMO] = A_MIMO, [X_RISA] = A_FELIZ, [X_MAREO] = A_MAREO, [X_SIESTA] = A_DUERME, [X_OYE] = A_ESCUCHA, [X_REPITE] = A_HABLA, [X_GANA] = A_FELIZ };
    bool triste = false;
    for (int i = 0; i < C_TOTAL; i++) triste |= D.v[i] < 25;
    float mx = 0, my = 0;
    if (s_x == X_NO) pantalla_mirada(.9f * sinf(en / 75.f), 0);
    else if (s_x != X_NADA) pantalla_cuadro(A[s_x], en);
    else if (triste) pantalla_cuadro(A_TRISTE, en);
    else if (mov_mirar(&mx, &my), mx * mx + my * my > .03f) pantalla_mirada(mx, my);
    else pantalla_cuadro(A_REPOSO, en);
    return false;
}
void mascota_volcar(void)
{
    static const float V[C_TOTAL] = { 90, 60, 75 };
    uint32_t t = 100000; float g[C_TOTAL]; memcpy(g, D.v, sizeof g);
    memcpy(D.v, V, sizeof V); mascota_abrir(t); s_saludo = 1;
    mascota_rato(t, false, 0, 0); lienzo_volcar("m reposo");
    empezar(X_COME, t); s_bocado = 1; mascota_rato(t + 1000, false, 0, 0); lienzo_volcar("m come");
    empezar(X_MIMO, t); s_mimo = t + 300; corazon(t, 200, 200); corazon(t + 200, 270, 240); mascota_rato(t + 400, false, 0, 0); lienzo_volcar("m mimo");
    D.v[C_COMIDA] = 15; s_todo = true; memset(s_co, 0, sizeof s_co); empezar(X_NADA, t); mascota_rato(t + 400, false, 0, 0); lienzo_volcar("m triste");
    jugar(t); for (int i = 0; i < N(s_b); i++) s_b[i].y = 90 + i * 70; s_b[2].pop = t; s_puntos = 5; burbujas(t + 100, false, 0, 0); lienzo_volcar("m juego");
    empezar(X_GANA, t); mascota_rato(t + 500, false, 0, 0); lienzo_volcar("m gana");
    memcpy(D.v, g, sizeof g); s_x = X_NADA; s_todo = true; s_cambio = 0;
}
