/* Los juegos de la mascota: burbujas, estatuas y respirar. */
#include <math.h>
#include <stdlib.h>
#include "esp_random.h"
#include "escenas.h"
#include "iconos.h"
#include "movimiento.h"
#include "sonidos.h"

#define CENTRO (LADO / 2)
#define FONDO 0x2B2438
#define N(a) ((int)(sizeof(a) / sizeof *(a)))
#define OCIO 25000                           /* si nadie toca, el juego se cierra */

/* ------------------------------------------------------------- burbujas */
#define META 12
static struct { float x, y, v, f; int r, c; uint32_t pop; } s_b[5];
static int s_puntos;
static uint32_t s_toco;
static void nacer(int i, float y)
{
    s_b[i].r = 36 + esp_random() % 13; s_b[i].x = 100 + i * 66 + (int)(esp_random() % 30) - 15; s_b[i].y = y;
    s_b[i].v = 42 + esp_random() % 34; s_b[i].f = esp_random() % 628 / 100.f; s_b[i].c = esp_random() % 5; s_b[i].pop = 0;
}
static void burbujas_abrir(uint32_t t) { s_puntos = 0; s_toco = t; for (int i = 0; i < N(s_b); i++) nacer(i, LADO + 20 + i * 2 % 5 * 60); suena(S_HOLA); }
static fin_t burbujas(const dedo_t *d)
{
    static const uint32_t C[5] = { 0xFF5F8F, 0x6FD3FF, 0xFFD23A, 0x7EE08A, 0xB58CFF };
    static uint32_t antes;
    uint32_t t = d->t;
    float dt = (t - antes) / 1000.f; if (dt > .1f) dt = .04f; antes = t;
    if (d->baja) {
        int k = -1, mejor = 0; s_toco = t;
        for (int i = 0; i < N(s_b); i++) {
            int dx = d->x - s_b[i].x, dy = d->y - s_b[i].y, e = dx * dx + dy * dy, r = s_b[i].r + 22;
            if (!s_b[i].pop && e < r * r && (k < 0 || e < mejor)) { k = i; mejor = e; }
        }
        if (k >= 0) { s_b[k].pop = t | 1; suena_escala(s_puntos); if (++s_puntos >= META) return E_GANA; }
    }
    if (t - s_toco > OCIO) return E_SALE;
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
    return E_SIGUE;
}
const escena_t BURBUJAS = { burbujas_abrir, burbujas };

/* ------------------------------------------------------------- estatuas */
#define RONDAS 5
#define PERDONA 800                          /* lo que se demora en frenar */
#define AGUANTA 2600
#define SE_MOVIO .24f
typedef enum { F_LISTO, F_BAILA, F_QUIETA, F_BIEN, F_UY } fase_t;
static fase_t s_fase;
static uint32_t s_desde, s_dura, s_nota;
static int s_trozo, s_gano, s_fallas;
static bool s_pinta;
static void fase(fase_t f, uint32_t t, uint32_t dura) { s_fase = f; s_desde = t; s_dura = dura; s_pinta = true; }
static void bailar(uint32_t t) { fase(F_BAILA, t, 4000 + esp_random() % 5000); s_nota = t; s_trozo = esp_random() % 4; }
static void estatuas_abrir(uint32_t t) { s_gano = s_fallas = 0; pantalla_limpiar(); fase(F_LISTO, t, 1300); suena(S_HOLA); }
static void estrellas(void) { for (int i = 0; i < RONDAS; i++) pantalla_boton(CENTRO + (i - RONDAS / 2) * 44, i == RONDAS / 2 ? 424 : abs(i - RONDAS / 2) == 1 ? 420 : 408, 19, i < s_gano ? 0x4A3A10 : FONDO, &I_ESTRELLA, i < s_gano ? 72 : 30); }
static fin_t estatuas(const dedo_t *d)
{
    uint32_t t = d->t, en = t - s_desde;
    if (s_fase == F_LISTO && en > s_dura) bailar(t);
    else if (s_fase == F_BAILA) {
        if (en > s_dura) { suena(S_QUIETO); fase(F_QUIETA, t, PERDONA + AGUANTA); }
        else if ((int32_t)(t - s_nota) >= 0) s_nota = t + suena_baile(s_trozo++) + 20;
    } else if (s_fase == F_QUIETA) {
        if (en > PERDONA && mov_fuerza() > SE_MOVIO) { suena(S_UY); s_fallas++; fase(F_UY, t, 1700); }
        else if (en > s_dura) { s_gano++; suena_escala(s_gano * 2); fase(F_BIEN, t, 1200); }
    } else if (s_fase == F_BIEN && en > s_dura) { if (s_gano >= RONDAS) return E_GANA; bailar(t); }
    else if (s_fase == F_UY && en > s_dura) { if (s_fallas >= 12) return E_SALE; bailar(t); }
    en = t - s_desde;
    bool quieta = s_fase == F_QUIETA;
    if (s_pinta) {
        s_pinta = false;
        for (int i = 0; i < 2; i++) pantalla_boton(i ? 396 : 70, CENTRO, 36, quieta ? 0x143A5C : 0x3A1A2C, quieta ? &I_COPO : &I_NOTA, quieta ? 110 : 120);
        estrellas();
    }
    adorno_t a[8]; int n = vestir(a, 0, true);
    if (s_fase == F_BAILA) for (int i = 0; i < 2; i++) { int e = (en + i * 600) % 1200; a[n++] = suelto(i ? 306 : 160, 250 - e / 8, 100 + e / 24, e < 800 ? 255 : 255 - (e - 800) * 255 / 400, &I_NOTA); }
    if (s_fase == F_BIEN) a[n++] = suelto(CENTRO, 190 - (int)en / 20, 120 + (int)en / 8, 255, &I_ESTRELLA);
    pantalla_adornos(a, n);
    if (quieta) pantalla_cuadro(A_REPOSO, 0); else pantalla_cuadro(s_fase == F_UY ? A_MAREO : A_FELIZ, en);
    if (d->baja && d->y > 380) return E_SALE;
    return E_SIGUE;
}
const escena_t ESTATUAS = { estatuas_abrir, estatuas };

/* ------------------------------------------------------------- respirar */
#define VECES 5
#define ENTRA 4000
#define GUARDA 700
#define SALE 5000
#define DESCANSA 800
#define CICLO (ENTRA + GUARDA + SALE + DESCANSA)
static int s_soplo;
static void respirar_abrir(uint32_t t) { s_desde = t + 800; s_soplo = -1; pantalla_limpiar(); }
static float suave(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static fin_t respirar(const dedo_t *d)
{
    int32_t en = d->t - s_desde;
    if (en < 0) en = 0;
    int vez = en / CICLO, e = en % CICLO;
    if (vez >= VECES) return E_GANA;
    bool entra = e < ENTRA;
    float k = entra ? suave((float)e / ENTRA) : e < ENTRA + GUARDA ? 1 : 1 - suave((float)(e - ENTRA - GUARDA) / SALE);
    int mitad = vez * 2 + (e >= ENTRA + GUARDA);
    if (mitad != s_soplo) { s_soplo = mitad; suena(mitad & 1 ? S_SOPLA : S_INSPIRA); }
    adorno_t a[2]; pantalla_adornos(a, vestir(a, 0, true));
    pantalla_inflada(A_REPOSO, 0, 78 + (INFLA_MAX - 78) * k);
    static int antes; int g = 360 * (vez * CICLO + e) / (VECES * CICLO);
    if (abs(g - antes) > 2) { antes = g; pantalla_arco(0, g, entra ? 0x6FD3FF : 0x7EE08A); }
    return E_SIGUE;
}
const escena_t RESPIRAR = { respirar_abrir, respirar };
