/* Un dibujo que papa hizo en el celular: aparece trazo a trazo, como el lo hizo. Formato en el contrato del servidor:
 * por trazo, color u8, grosor u8, cuantos puntos u16, y los puntos x, y de 0 a 232 (la mitad de la pantalla). */
#include <stdlib.h>
#include "esp_heap_caps.h"
#include "escenas.h"
#include "sonidos.h"
#include "voz.h"

#define D_MAX 12000
#define SE_QUEDA 15000                       /* ya terminado, cuanto se ve si nadie lo toca */
static const uint32_t COLOR[] = { 0xFFFFFF, 0xFF2F6E, 0xFF8A3C, 0xFFD23A, 0x57D38C, 0x3F8BEA, 0xB58CFF, 0x9A5B34 };
static uint8_t *s_d;
static int s_n, s_p, s_faltan, s_id, s_total, s_van;
static int s_x, s_y, s_r; static uint32_t s_rgb;
static bool s_sigue;                         /* ya hay un punto anterior en este trazo */
static uint32_t s_t0, s_fin;

/* El proximo punto, o false si no hay mas. Un trazo incompleto termina el dibujo. */
static bool punto(int *x, int *y)
{
    while (!s_faltan) {
        if (s_p + 4 > s_n) return false;
        s_rgb = COLOR[s_d[s_p] & 7]; s_r = s_d[s_p + 1] < 1 ? 2 : s_d[s_p + 1] > 12 ? 24 : s_d[s_p + 1] * 2;
        s_faltan = s_d[s_p + 2] | s_d[s_p + 3] << 8; s_p += 4; s_sigue = false;
    }
    if (s_p + 2 > s_n) return false;
    *x = s_d[s_p] * 2; *y = s_d[s_p + 1] * 2; s_p += 2; s_faltan--;
    return true;
}
static void abrir(uint32_t t)
{
    if (!s_d) s_d = heap_caps_malloc(D_MAX, MALLOC_CAP_SPIRAM);
    s_n = s_d ? voz_carta_copiar(s_d, D_MAX, &s_id) : 0;
    s_p = s_faltan = s_van = s_total = 0; s_sigue = false; s_t0 = t; s_fin = 0;
    for (int x, y; punto(&x, &y);) s_total++;
    s_p = s_faltan = 0; s_sigue = false;
    pantalla_limpiar();
}
static fin_t rato(const dedo_t *d)
{
    if (!s_total) { if (s_n) voz_carta_vista(s_id); return E_SALE; }      /* vacio: que no se quede esperando */
    if (s_fin) return (d->baja && d->t - s_fin > 500) || d->t - s_fin > SE_QUEDA ? E_GANA : E_SIGUE;
    int dura = s_total * 12; dura = dura < 1500 ? 1500 : dura > 9000 ? 9000 : dura;
    int debe = d->baja && d->t - s_t0 > 500 ? s_total : (int64_t)s_total * (d->t - s_t0) / dura;      /* un toque lo completa */
    int a = LADO, b = LADO, c = 0, e = 0, x, y;
    while (s_van < debe && punto(&x, &y)) {
        if (!s_sigue) { s_x = x; s_y = y; }
        lienzo_trazo(s_x, s_y, x, y, s_r, s_rgb);
        int m = s_r + 2, x0 = s_x < x ? s_x : x, x1 = s_x > x ? s_x : x, y0 = s_y < y ? s_y : y, y1 = s_y > y ? s_y : y;
        if (x0 - m < a) a = x0 - m;
        if (y0 - m < b) b = y0 - m;
        if (x1 + m > c) c = x1 + m;
        if (y1 + m > e) e = y1 + m;
        s_x = x; s_y = y; s_sigue = true; s_van++;
    }
    if (c > a) lienzo_enviar_parte(a, b, c - a, e - b);
    if (s_van >= s_total) { s_fin = d->t | 1; voz_carta_vista(s_id); suena(S_RICO); }
    return E_SIGUE;
}
const escena_t DIBUJO = { abrir, rato };
