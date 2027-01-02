#include "pantalla.h"
#include <math.h>
#include <string.h>
#include "bsp/display.h"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_jpeg_common.h"
#include "esp_jpeg_dec.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "qrcode.h"
#include "fuentes.h"
#include "puntos.h"

static const char *TAG = "pantalla";
#define TE_GPIO GPIO_NUM_13
#define TROZO (LADO * 20 * 2)      /* cada envio sale de RAM interna, por DMA */

typedef struct __attribute__((packed)) { char magia[4]; uint16_t ver, n, x, y, w, h; uint32_t datos; } cab_t;
typedef struct __attribute__((packed)) { char nombre[8]; uint16_t n, fps; uint32_t primero; } est_t;
typedef struct __attribute__((packed)) { uint32_t off, len; } ind_t;
typedef struct { uint16_t x, y, ang; uint8_t alfa; } anillo_t;

static esp_lcd_panel_handle_t s_panel;
static esp_lcd_panel_io_handle_t s_io;
static SemaphoreHandle_t s_libres, s_te;
static uint8_t *s_dma[2];
static int s_cual;
static uint16_t *s_fb;              /* pantalla completa, RGB565 big endian */
static uint8_t *s_img;              /* cuadro decodificado */
#define COPETE 72                   /* filas libres encima de s_img, para los sombreros */
static uint16_t *s_lona;            /* donde empiezan esas filas */
static const uint8_t *s_pak;
static const cab_t *s_cab;
static const est_t *s_est;
static const ind_t *s_ind;
static anillo_t *s_anillo;
static int s_nanillo;
static jpeg_dec_handle_t s_jpg;
static int s_antes = -1;            /* ultimo cuadro enviado */

const fuente_t *fuente_hora(void) { return &F_HORA; }
const fuente_t *fuente_texto(void) { return &F_TEXTO; }

static IRAM_ATTR bool enviado(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *c)
{
    BaseType_t alto = pdFALSE;
    xSemaphoreGiveFromISR(s_libres, &alto);
    return alto == pdTRUE;
}
static IRAM_ATTR void te_isr(void *a)
{
    BaseType_t alto = pdFALSE;
    xSemaphoreGiveFromISR(s_te, &alto);
    portYIELD_FROM_ISR(alto);
}
static inline uint16_t color(uint32_t c, int alfa)
{
    int r = ((c >> 16) & 255) * alfa / 255, g = ((c >> 8) & 255) * alfa / 255, b = (c & 255) * alfa / 255;
    return __builtin_bswap16((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}
/* x, y, w y h pares: el CO5300 lo exige. paso = pixeles por fila en el origen. */
static void enviar(const uint16_t *src, int paso, int x, int y, int w, int h)
{
    int filas = (TROZO / (w * 2)) & ~1;
    for (int f = 0; f < h; f += filas) {
        int n = h - f < filas ? h - f : filas;
        xSemaphoreTake(s_libres, portMAX_DELAY);
        uint8_t *d = s_dma[s_cual ^= 1];
        for (int i = 0; i < n; i++) memcpy(d + i * w * 2, src + (f + i) * paso, w * 2);
        if (esp_lcd_panel_draw_bitmap(s_panel, x, y + f, x + w, y + f + n, d) != ESP_OK) xSemaphoreGive(s_libres);
    }
}
static void enviar_fb(int x, int y, int w, int h) { enviar(s_fb + y * LADO + x, LADO, x, y, w, h); }

void pantalla_limpiar(void)
{
    s_antes = -1;
    memset(s_fb, 0, LADO * LADO * 2);
    enviar_fb(0, 0, LADO, LADO);
}
void pantalla_brillo(int pct)
{
    uint8_t v = pct * 255 / 100;
    esp_lcd_panel_io_tx_param(s_io, (0x02 << 24) | (0x51 << 8), &v, 1);
}
static void orden(int c) { esp_lcd_panel_io_tx_param(s_io, (0x02 << 24) | (c << 8), NULL, 0); }
void pantalla_dormir(void) { orden(0x28); orden(0x10); }        /* conserva la configuracion */
void pantalla_despertar(void) { orden(0x11); }
void pantalla_mostrar(void) { orden(0x29); }
#define MAX_ADORNOS 10
static adorno_t s_ad[MAX_ADORNOS];
static int s_nad;
static bool s_cambio_ad, s_copete;  /* los adornos no son los del ultimo cuadro; ese cuadro uso las filas de encima */
/* Un color de 16 bits abierto en 32, con huecos entre los canales: se mezclan los tres de una vez. k de 0 a 32. */
#define ABRE(c) (((c) | (uint32_t)(c) << 16) & 0x07E0F81F)
static inline uint32_t entre(uint32_t a, uint32_t b, int k) { return (a * (32 - k) + b * k) >> 5 & 0x07E0F81F; }
static inline void poner(uint16_t *p, uint32_t c, int a)      /* a de 0 a 255 */
{
    int k = (a * 33) >> 8;
    if (k < 32) c = entre(ABRE(__builtin_bswap16(*p)), c, k);
    *p = __builtin_bswap16(c | c >> 16);
}
/* La parte del icono que no es transparente: los disfraces dejan mucho vacio alrededor. Se mide una vez. */
typedef struct { const uint8_t *px; int16_t x0, y0, x1, y1; } util_t;
static const util_t *util(const icono_t *ic)
{
    static util_t t[24]; static int sigue;
    for (int i = 0; i < 24; i++) if (t[i].px == ic->px) return &t[i];
    util_t *u = &t[sigue++ % 24];
    *u = (util_t){ ic->px, ic->lado, ic->lado, 0, 0 };
    for (int j = 0; j < ic->lado; j++) for (int i = 0; i < ic->lado; i++) if (ic->px[(j * ic->lado + i) * 3 + 2]) {
        if (i < u->x0) u->x0 = i;
        if (i >= u->x1) u->x1 = i + 1;
        if (j < u->y0) u->y0 = j;
        u->y1 = j + 1;
    }
    return u;
}
/* Agrandado o girado: el color del vecino mas cercano y el borde suavizado entre los cuatro. u, v en 1/65536 de pixel.
 * k: x0, y0, x1, y1 y lo que avanzan u y v por columna. Se compila dos veces, una por cada valor de fino. */
static inline __attribute__((always_inline)) void filas(uint16_t *d, int ancho, const icono_t *ic, const int k[6], float cx, float cy, float ux, float uy, float u0, int alfa, bool fino)
{
    const int lado = ic->lado, paso = lado * 3, ultimo = lado - 1, du = k[4], dv = k[5];
    const uint8_t *px = ic->px;
    for (int Y = k[1]; Y < k[3]; Y++) {
        int u = (k[0] - cx) * ux + (Y - cy) * uy + u0, v = (Y - cy) * ux - (k[0] - cx) * uy + u0;
        uint16_t *o = d + Y * ancho + k[0], *fin = o + k[2] - k[0];
        for (; o < fin; o++, u += du, v += dv) {
            int i = u >> 16, j = v >> 16;
            if ((unsigned)i >= (unsigned)ultimo || (unsigned)j >= (unsigned)ultimo) continue;
            const uint8_t *p = px + j * paso + i * 3, *r = p + paso;
            if (!(p[2] | p[5] | r[2] | r[5])) continue;
            int fu = u >> 11 & 31, fv = v >> 11 & 31, a = p[2] & p[5] & r[2] & r[5];
            if (a != 255) { a = ((p[2] * (32 - fu) + p[5] * fu) * (32 - fv) + (r[2] * (32 - fu) + r[5] * fu) * fv) >> 10; if (!a) continue; }
            a = a * alfa >> 8;
            if (fino) { poner(o, entre(entre(ABRE(p[0] << 8 | p[1]), ABRE(p[3] << 8 | p[4]), fu), entre(ABRE(r[0] << 8 | r[1]), ABRE(r[3] << 8 | r[4]), fu), fv), a); continue; }
            const uint8_t *z = (fv > 15 ? r : p) + (fu > 15 ? 3 : 0);
            if (a >= 250) *o = (uint16_t)(z[1] << 8 | z[0]);
            else poner(o, ABRE(z[0] << 8 | z[1]), a);
        }
    }
}
/* Dibuja un icono sobre una imagen de ancho x alto, centrado en cx, cy. */
static void estampar(uint16_t *d, int ancho, int alto, float cx, float cy, const icono_t *ic, int pct, int alfa, float giro)
{
    const int lado = ic->lado, paso = lado * 3;
    if (pct * lado < 200) return;
    const util_t *q = util(ic);
    if (q->x1 <= q->x0) return;
    if (pct == 100 && !giro) {
        int x0 = lroundf(cx) - lado / 2, y0 = lroundf(cy) - lado / 2;
        int i0 = x0 + q->x0 < 0 ? -x0 : q->x0, i1 = x0 + q->x1 > ancho ? ancho - x0 : q->x1;
        for (int j = y0 + q->y0 < 0 ? -y0 : q->y0; j < q->y1 && y0 + j < alto; j++) for (int i = i0; i < i1; i++) {
            const uint8_t *p = ic->px + j * paso + i * 3;
            if (p[2]) poner(&d[(y0 + j) * ancho + x0 + i], ABRE(p[0] << 8 | p[1]), p[2] * alfa >> 8);
        }
        return;
    }
    float e = pct / 100.f, c = cosf(giro), s = sinf(giro), hw = (q->x1 - q->x0) / 2.f + 1, hh = (q->y1 - q->y0) / 2.f + 1;
    float bx = (q->x0 + q->x1 - lado) / 2.f, by = (q->y0 + q->y1 - lado) / 2.f, mx = cx + e * (c * bx - s * by), my = cy + e * (s * bx + c * by);
    float ax = e * (fabsf(c) * hw + fabsf(s) * hh) + 1, ay = e * (fabsf(s) * hw + fabsf(c) * hh) + 1;
    int x0 = mx - ax, x1 = mx + ax + 1, y0 = my - ay, y1 = my + ay + 1;
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > ancho ? ancho : x1; y1 = y1 > alto ? alto : y1;
    const int k[6] = { x0, y0, x1, y1, c / e * 65536, -s / e * 65536 };
    const float u0 = (lado / 2.f - .5f) * 65536, ux = c / e * 65536, uy = s / e * 65536;
    /* tan grande se notan los cuadritos: mezcla tambien el color, que es mas lento */
    if (pct > 130) filas(d, ancho, ic, k, cx, cy, ux, uy, u0, alfa, true); else filas(d, ancho, ic, k, cx, cy, ux, uy, u0, alfa, false);
}
void pantalla_adornos(const adorno_t *a, int n)
{
    n = n > MAX_ADORNOS ? MAX_ADORNOS : n;
    if (n == s_nad && (!n || !memcmp(s_ad, a, n * sizeof *a))) return;
    s_nad = n; s_cambio_ad = true;
    if (n) memcpy(s_ad, a, n * sizeof *a);
}
/* Deja el cuadro k en s_img, con sus adornos. */
static bool armar(int k, bool *copete)
{
    jpeg_dec_io_t io = { .inbuf = (uint8_t *)s_pak + s_cab->datos + s_ind[k].off, .inbuf_len = s_ind[k].len, .outbuf = s_img };
    jpeg_dec_header_info_t inf;
    if (jpeg_dec_parse_header(s_jpg, &io, &inf) != JPEG_ERR_OK || inf.width != s_cab->w || inf.height != s_cab->h ||
        jpeg_dec_process(s_jpg, &io) != JPEG_ERR_OK) {
        ESP_LOGE(TAG, "cuadro %d ilegible", k);
        return false;
    }
    memset(s_lona, 0, COPETE * s_cab->w * 2);
    for (int i = 0; i < s_nad; i++) {
        const adorno_t *a = &s_ad[i];
        float x = a->x, y = a->y, g = 0;
        if (a->pega) {
            const int16_t *p = PUNTOS[k] + (a->pega == PEGA_CARA ? 3 : 0);
            float sube = a->pega == PEGA_CABEZA ? a->ic->lado * a->pct / 200.f : 0;
            g = p[2] * (float)M_PI / 1800;
            x = p[0] / 10.f + cosf(g) * a->x - sinf(g) * (a->y - sube); y = p[1] / 10.f + sinf(g) * a->x + cosf(g) * (a->y - sube);
        }
        *copete |= y - a->ic->lado * a->pct / 180.f < s_cab->y;
        estampar(s_lona, s_cab->w, s_cab->h + COPETE, x - s_cab->x, y - s_cab->y + COPETE, a->ic, a->pct, a->alfa, g);
    }
    return true;
}
static void sincronizar(void) { xSemaphoreTake(s_te, 0); xSemaphoreTake(s_te, pdMS_TO_TICKS(20)); }      /* empieza con el barrido, para no partir la imagen */
static bool cuadro(int k)
{
    bool copete = false;
    if (k == s_antes && !s_cambio_ad) return true;
    if (!armar(k, &copete)) return false;
    s_antes = k; s_cambio_ad = false;
    int sube = copete || s_copete ? COPETE : 0;      /* una vez mas al quitarlo, para borrarlo */
    s_copete = copete;
    sincronizar();
    enviar((uint16_t *)s_img - sube * s_cab->w, s_cab->w, s_cab->x, s_cab->y - sube, s_cab->w, s_cab->h + sube);
    return true;
}
bool pantalla_inflada(anim_t a, uint32_t ms, int pct)
{
    const est_t *e = &s_est[a];
    bool copete = false;
    if (!armar(e->primero + (ms * e->fps / 1000) % e->n, &copete)) return false;
    s_antes = -1; s_cambio_ad = true; s_copete = false;
    const int w = s_cab->w, h = s_cab->h + COPETE, W = (w * INFLA_MAX / 100 + 3) & ~1, H = (h * INFLA_MAX / 100 + 3) & ~1;
    const int px = s_cab->x + w / 2, py = s_cab->y + s_cab->h * 3 / 4;      /* crece desde la barriga */
    const int x0 = (px - W / 2) & ~1, y1 = (py + s_cab->h * INFLA_MAX / 400 + 3) & ~1, y0 = y1 - H < 0 ? 0 : (y1 - H) & ~1, paso = 6553600 / pct;
    for (int Y = y0; Y < y1; Y++) {
        uint16_t *d = s_fb + Y * LADO + x0;
        int j = ((Y - py) * paso >> 16) + COPETE + s_cab->h * 3 / 4, i = (x0 - px) * paso + (w / 2 << 16);
        if (j < 0 || j >= h) { memset(d, 0, W * 2); continue; }
        const uint16_t *o = s_lona + j * w;
        for (int X = 0; X < W; X++, i += paso) d[X] = (unsigned)(i >> 16) < w ? o[i >> 16] : 0;
    }
    sincronizar();
    enviar_fb(x0, y0, W, y1 - y0);
    return true;
}
bool pantalla_cuadro(anim_t a, uint32_t ms) { const est_t *e = &s_est[a]; return cuadro(e->primero + (ms * e->fps / 1000) % e->n); }
#define MIRA_COL 13                 /* la misma rejilla de capsula.py */
#define MIRA_FIL 9
bool pantalla_mirada(float x, float y)
{
    int c = lroundf((x + 1) / 2 * (MIRA_COL - 1)), f = lroundf((y + 1) / 2 * (MIRA_FIL - 1));
    c = c < 0 ? 0 : c >= MIRA_COL ? MIRA_COL - 1 : c; f = f < 0 ? 0 : f >= MIRA_FIL ? MIRA_FIL - 1 : f;
    return cuadro(s_est[A_MIRA].primero + f * MIRA_COL + c);
}
static int siguiente(const char **p)
{
    const uint8_t *s = (const uint8_t *)*p;
    int c = *s++;
    if (c >= 0xE0 && s[0] && s[1]) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
    else if (c >= 0xC0 && s[0]) { c = (c & 31) << 6 | (s[0] & 63); s++; }
    *p = (const char *)s;
    return c;
}
static const glifo_t *glifo(const fuente_t *f, int cp)
{
    for (int i = 0; i < f->n; i++) if (f->g[i].cp == cp) return &f->g[i];
    return NULL;
}
/* Zona de los textos: lo que franja() sabe borrar. Nada se escribe fuera de ella. */
static inline bool dentro(int X, int Y) { int i = X - LADO / 2, j = Y - LADO / 2; return i * i + j * j < 215 * 215; }
/* Borra un renglon entero, de lado a lado, sin tocar el anillo del borde. Devuelve la caja que hay que enviar. */
static void franja(int y0, int alto, int *x0, int *w)
{
    int mayor = 0;
    for (int Y = y0; Y < y0 + alto; Y++) {
        int dy = abs(Y - LADO / 2), m = dy < 216 ? (int)sqrtf(216 * 216 - dy * dy) : 0;
        if (m) memset(s_fb + Y * LADO + LADO / 2 - m, 0, m * 4);
        if (m > mayor) mayor = m;
    }
    *x0 = (LADO / 2 - mayor) & ~1;
    *w = (LADO / 2 + mayor + 1 - *x0) & ~1;
}
void pantalla_texto(int y, const char *s, const fuente_t *f, uint32_t rgb)
{
    int ancho = 0, y0 = (y - 24) & ~1, alto = 48;
    for (const char *p = s; *p;) { const glifo_t *g = glifo(f, siguiente(&p)); if (g) ancho += g->av; }
    int x0, w;
    franja(y0, alto, &x0, &w);
    int x = LADO / 2 - ancho / 2;
    for (const char *p = s; *p;) {
        const glifo_t *g = glifo(f, siguiente(&p));
        if (!g) continue;
        for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++) {
            int a = f->px[g->off + j * g->w + i], X = x + g->x + i, Y = y - f->centro + g->y + j;
            if (a && dentro(X, Y)) s_fb[Y * LADO + X] = color(rgb, a);
        }
        x += g->av;
    }
    enviar_fb(x0, y0, w, alto);
}
void pantalla_texto_largo(int y, const char *s, const fuente_t *f, uint32_t rgb, uint32_t ms)
{
    int ancho = 0, y0 = (y - 24) & ~1, alto = 48, dy = abs(y - LADO / 2) + 14;
    for (const char *p = s; *p;) { const glifo_t *g = glifo(f, siguiente(&p)); if (g) ancho += g->av; }
    int medio = (int)sqrtf(216 * 216 - dy * dy) & ~1;
    if (ancho <= medio * 2 - 8) { pantalla_texto(y, s, f, rgb); return; }
    int x0 = LADO / 2 - medio, x1 = LADO / 2 + medio, falta = ancho - medio * 2 + 16, corre = ms < 900 ? 0 : (ms - 900) * 9 / 100;
    if (corre > falta) corre = falta;
    int cx0, cw;
    franja(y0, alto, &cx0, &cw);
    int x = x0 + 8 - corre;
    for (const char *p = s; *p && x < x1;) {
        const glifo_t *g = glifo(f, siguiente(&p));
        if (!g) continue;
        for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++) {
            int a = f->px[g->off + j * g->w + i], X = x + g->x + i, Y = y - f->centro + g->y + j;
            if (a && X >= x0 && X < x1 && Y >= y0 && Y < y0 + alto && dentro(X, Y)) s_fb[Y * LADO + X] = color(rgb, a);
        }
        x += g->av;
    }
    enviar_fb(cx0, y0, cw, alto);
}
static void orillas(void);
void pantalla_arco(int inicio, int ancho, uint32_t rgb)
{
    inicio = ((inicio % 360) + 360) % 360;
    uint32_t a0 = inicio * 65536 / 360, aw = ancho >= 360 ? 65536 : ancho * 65536 / 360;
    for (int i = 0; i < s_nanillo; i++) {
        anillo_t *p = &s_anillo[i];
        bool si = ((p->ang - a0) & 0xFFFF) < aw;
        s_fb[p->y * LADO + p->x] = si ? color(rgb, p->alfa) : 0;
    }
    orillas();
}
static void orillas(void)
{
    for (int y = 0; y < LADO; y += 16) {           /* solo las orillas que ocupa el anillo */
        int h = y + 16 > LADO ? LADO - y : 16;
        int d1 = abs(y - LADO / 2), d2 = abs(y + h - LADO / 2), lejos = d1 > d2 ? d1 : d2, cerca = d1 < d2 ? d1 : d2;
        if (y < LADO / 2 && y + h > LADO / 2) cerca = 0;
        if (cerca > 230) continue;
        int fuera = sqrtf(230 * 230 - cerca * cerca) + 2, dentro = lejos < 217 ? sqrtf(217 * 217 - lejos * lejos) - 2 : 0;
        if (fuera > 233) fuera = 233;
        int x0 = (LADO / 2 - fuera) & ~1, w = (fuera - dentro + 3) & ~1;
        if (dentro < 8) { enviar_fb(x0, y, (fuera * 2) & ~1, h); continue; }
        enviar_fb(x0, y, w, h);
        enviar_fb(LADO - x0 - w, y, w, h);
    }
}
void pantalla_tramos(const tramo_t *a, int n)
{
    for (int i = 0; i < s_nanillo; i++) {
        anillo_t *p = &s_anillo[i];
        uint16_t c = 0;
        for (int k = 0; k < n; k++) {
            int g = ((p->ang * 360 >> 16) - a[k].ini + 720) % 360;
            if (g < a[k].total) { c = color(g < a[k].lleno ? a[k].rgb : a[k].fondo, p->alfa); break; }
        }
        s_fb[p->y * LADO + p->x] = c;
    }
    orillas();
}
void lienzo_icono(int cx, int cy, const icono_t *ic, int pct, int alfa) { estampar(s_fb, LADO, LADO, cx, cy, ic, pct, alfa, 0); }
void pantalla_boton(int cx, int cy, int r, uint32_t fondo, const icono_t *ic, int pct)
{
    lienzo_disco(cx, cy, r, fondo);
    lienzo_icono(cx, cy, ic, pct, 255);
    enviar_fb((cx - r) & ~1, (cy - r) & ~1, (r * 2 + 3) & ~1, (r * 2 + 3) & ~1);
}
const fuente_t *fuente_titulo(void) { return &F_TITULO; }
const fuente_t *fuente_grande(void) { return &F_GRANDE; }
static uint16_t mezcla(uint32_t c, uint32_t f, int a)
{
    uint32_t r = 0;
    for (int d = 16; d >= 0; d -= 8) r |= (((c >> d & 255) * a + (f >> d & 255) * (255 - a)) / 255) << d;
    return color(r, 255);
}
void lienzo_borrar(void) { memset(s_fb, 0, LADO * LADO * 2); s_antes = -1; }
void lienzo_texto(int cx, int y, const char *s, const fuente_t *f, uint32_t rgb, uint32_t fondo)
{
    int ancho = 0;
    for (const char *p = s; *p;) { const glifo_t *g = glifo(f, siguiente(&p)); if (g) ancho += g->av; }
    int x = cx - ancho / 2;
    if (x >= LADO || x + ancho <= 0) return;
    for (const char *p = s; *p;) {
        const glifo_t *g = glifo(f, siguiente(&p));
        if (!g) continue;
        for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++) {
            int a = f->px[g->off + j * g->w + i], X = x + g->x + i, Y = y - f->centro + g->y + j;
            if (a && X >= 0 && X < LADO && Y >= 0 && Y < LADO) s_fb[Y * LADO + X] = mezcla(rgb, fondo, a);
        }
        x += g->av;
    }
}
void lienzo_disco(int cx, int cy, int r, uint32_t rgb)
{
    uint16_t c = color(rgb, 255);
    for (int j = -r; j <= r; j++) {
        int Y = cy + j;
        if (Y < 0 || Y >= LADO) continue;
        float m = sqrtf(r * r - j * j);      /* medio ancho de esta fila */
        int lleno = m;
        for (int i = -lleno - 1; i <= lleno + 1; i++) {
            int X = cx + i;
            if (X < 0 || X >= LADO) continue;
            uint16_t *p = &s_fb[Y * LADO + X];
            float borde = abs(i) < lleno - 2 && abs(j) < r - 2 ? 1 : r + .5f - sqrtf(i * i + j * j);
            if (borde >= 1) { *p = c; continue; }
            if (borde <= 0) continue;
            int f = __builtin_bswap16(*p), a = borde * 255;      /* la orilla se mezcla con lo que haya debajo */
            *p = mezcla(rgb, (f >> 11) << 19 | (f >> 5 & 63) << 10 | (f & 31) << 3, a);
        }
    }
}
void lienzo_barra(int x, int y, int w, int h, uint32_t rgb)
{
    uint16_t c = color(rgb, 255);
    for (int j = y < 0 ? 0 : y; j < y + h && j < LADO; j++) for (int i = x < 0 ? 0 : x; i < x + w && i < LADO; i++) s_fb[j * LADO + i] = c;
}
void lienzo_anillo(int inicio, int ancho, uint32_t rgb, int total, uint32_t fondo)
{
    uint32_t a0 = ((inicio % 360 + 360) % 360) * 65536 / 360, aw = ancho >= 360 ? 65536 : ancho * 65536 / 360, at = total >= 360 ? 65536 : total * 65536 / 360;
    for (int i = 0; i < s_nanillo; i++) {
        anillo_t *p = &s_anillo[i];
        uint32_t a = (p->ang - a0) & 0xFFFF;
        if (a < aw) s_fb[p->y * LADO + p->x] = color(rgb, p->alfa);
        else if (a < at) s_fb[p->y * LADO + p->x] = color(fondo, p->alfa);
    }
}
void lienzo_trazo(int x0, int y0, int x1, int y1, int r, uint32_t rgb)
{
    uint16_t c = color(rgb, 255);
    int a = (x0 < x1 ? x0 : x1) - r - 1, b = (x0 > x1 ? x0 : x1) + r + 1, d = (y0 < y1 ? y0 : y1) - r - 1, e = (y0 > y1 ? y0 : y1) + r + 1;
    float vx = x1 - x0, vy = y1 - y0, l = vx * vx + vy * vy;
    for (int y = d < 0 ? 0 : d; y <= e && y < LADO; y++) for (int x = a < 0 ? 0 : a; x <= b && x < LADO; x++) {
        float px = x - x0, py = y - y0, k = l > 0 ? (px * vx + py * vy) / l : 0;
        k = k < 0 ? 0 : k > 1 ? 1 : k; px -= k * vx; py -= k * vy;
        float borde = r + .5f - sqrtf(px * px + py * py);
        uint16_t *p = &s_fb[y * LADO + x];
        if (borde >= 1) *p = c;
        else if (borde > 0) {                /* mezcla con lo que ya habia */
            uint16_t q = __builtin_bswap16(*p); int al = borde * 255;
            *p = mezcla(rgb, (q >> 11) << 19 | (q >> 5 & 63) << 10 | (q & 31) << 3, al);
        }
    }
}
void lienzo_enviar_parte(int x, int y, int w, int h)
{
    int b = x + w, e = y + h;
    x = x < 0 ? 0 : x & ~1; y = y < 0 ? 0 : y & ~1; b = b > LADO ? LADO : (b + 1) & ~1; e = e > LADO ? LADO : (e + 1) & ~1;
    if (b > x && e > y) enviar_fb(x, y, b - x, e - y);
}
void lienzo_enviar(void)
{
    sincronizar();
    enviar_fb(0, 0, LADO, LADO);
}
void lienzo_volcar(const char *nombre)
{
    printf("\nVOLCADO %s\n", nombre);
    for (int y = 0; y < LADO; y += 2) {
        for (int x = 0; x < LADO; x += 2) {
            int i = x - s_cab->x, j = y - s_cab->y;
            bool cara = s_antes >= 0 && i >= 0 && i < s_cab->w && j >= (s_copete ? -COPETE : 0) && j < s_cab->h;
            printf("%04x", __builtin_bswap16(cara ? s_lona[(j + COPETE) * s_cab->w + i] : s_fb[y * LADO + x]));
        }
        printf("\n");
        if (y % 32 == 0) vTaskDelay(1);
    }
    printf("FIN\n");
}
static void qr_dibuja(esp_qrcode_handle_t q, void *u)
{
    int n = esp_qrcode_get_size(q), k = 216 / (n + 4), t = k * (n + 4), o = ((LADO - t) / 2) & ~1;
    for (int y = 0; y < t; y++) for (int x = 0; x < t; x++)
        s_fb[(o + y) * LADO + o + x] = esp_qrcode_get_module(q, x / k - 2, y / k - 2) ? 0 : 0xFFFF;
    enviar_fb(o, o, (t + 1) & ~1, (t + 1) & ~1);
}
void pantalla_qr(const char *texto)
{
    esp_qrcode_config_t c = { .display_func_with_cb = qr_dibuja, .max_qrcode_version = 8, .qrcode_ecc_level = ESP_QRCODE_ECC_MED, .user_data = (void *)1 };
    esp_qrcode_generate(&c, texto);
}
static esp_err_t abrir_animaciones(void)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "anim");
    ESP_RETURN_ON_FALSE(p, ESP_ERR_NOT_FOUND, TAG, "falta la particion anim");
    esp_partition_mmap_handle_t h;
    ESP_RETURN_ON_ERROR(esp_partition_mmap(p, 0, p->size, ESP_PARTITION_MMAP_DATA, (const void **)&s_pak, &h), TAG, "mmap");
    s_cab = (const cab_t *)s_pak;
    ESP_RETURN_ON_FALSE(!memcmp(s_cab->magia, "LOLO", 4) && s_cab->n == A_TOTAL, ESP_ERR_INVALID_VERSION, TAG, "anim.bin invalido");
    s_est = (const est_t *)(s_cab + 1);
    s_ind = (const ind_t *)(s_est + s_cab->n);
    int total = 0; for (int i = 0; i < s_cab->n; i++) total += s_est[i].n;
    ESP_RETURN_ON_FALSE(total == sizeof PUNTOS / sizeof PUNTOS[0], ESP_ERR_INVALID_VERSION, TAG, "puntos.h no es de este anim.bin");
    s_lona = jpeg_calloc_align(s_cab->w * (s_cab->h + COPETE) * 2, 16);      /* w es multiplo de 16: s_img tambien queda alineado */
    s_img = (uint8_t *)(s_lona + COPETE * s_cab->w);
    jpeg_dec_config_t c = DEFAULT_JPEG_DEC_CONFIG();
    c.output_type = JPEG_PIXEL_FORMAT_RGB565_BE;
    ESP_RETURN_ON_FALSE(s_lona && jpeg_dec_open(&c, &s_jpg) == JPEG_ERR_OK, ESP_ERR_NO_MEM, TAG, "decodificador");
    ESP_LOGI(TAG, "personaje %dx%d en %d,%d", s_cab->w, s_cab->h, s_cab->x, s_cab->y);
    return ESP_OK;
}
esp_err_t pantalla_init(void)
{
    esp_log_level_set("QRCODE", ESP_LOG_WARN);      /* escribe el texto del codigo, que trae claves */
    s_libres = xSemaphoreCreateCounting(2, 2);
    s_te = xSemaphoreCreateBinary();
    for (int i = 0; i < 2; i++) s_dma[i] = heap_caps_malloc(TROZO, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_fb = heap_caps_calloc(LADO * LADO, 2, MALLOC_CAP_SPIRAM);
    s_anillo = heap_caps_malloc(16000 * sizeof(anillo_t), MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_libres && s_te && s_dma[0] && s_dma[1] && s_fb && s_anillo, ESP_ERR_NO_MEM, TAG, "memoria");
    for (int y = 0; y < LADO; y++) for (int x = 0; x < LADO; x++) {
        float dx = x - 232.5f, dy = y - 232.5f, b = 4.5f - fabsf(sqrtf(dx * dx + dy * dy) - 224);
        if (b <= 0 || s_nanillo >= 16000) continue;
        float g = atan2f(dx, -dy) / (2 * (float)M_PI); if (g < 0) g += 1;
        s_anillo[s_nanillo++] = (anillo_t){ x, y, (uint16_t)(g * 65535), b >= 1 ? 255 : b * 255 };
    }
    const bsp_display_config_t c = { .max_transfer_sz = TROZO };
    ESP_RETURN_ON_ERROR(bsp_display_new(&c, &s_panel, &s_io), TAG, "panel");
    const esp_lcd_panel_io_callbacks_t cb = { .on_color_trans_done = enviado };
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_register_event_callbacks(s_io, &cb, NULL), TAG, "eventos");
    const gpio_config_t te = { .pin_bit_mask = 1ULL << TE_GPIO, .mode = GPIO_MODE_INPUT, .intr_type = GPIO_INTR_POSEDGE };
    gpio_config(&te);
    esp_err_t r = gpio_install_isr_service(0);
    if (r != ESP_OK && r != ESP_ERR_INVALID_STATE) return r;
    gpio_isr_handler_add(TE_GPIO, te_isr, NULL);
    pantalla_limpiar();
    pantalla_brillo(80);
    return abrir_animaciones();
}
