/* Las cosas de la mochila: la rutina, los disfraces y el album. Y el menu de tres discos. */
#include <math.h>
#include <stdlib.h>
#include "diario.h"
#include "escenas.h"
#include "iconos.h"
#include "sonidos.h"

#define CENTRO (LADO / 2)
#define FONDO 0x2B2438
#define OCIO 20000
static uint32_t s_toco;
static bool cerca(const dedo_t *d, int x, int y, int r) { int dx = d->x - x, dy = d->y - y; return dx * dx + dy * dy < r * r; }

/* ----------------------------------------------------------------- menu */
static const icono_t *s_ic[3];
static uint32_t s_fondo[3], s_elige_t;
static int s_elige;
static const int TX[3] = { 233, 126, 340 }, TY[3] = { 118, 303, 303 };
void trio_abrir(uint32_t t, const icono_t *const ic[3], const uint32_t fondo[3])
{
    for (int i = 0; i < 3; i++) { s_ic[i] = ic[i]; s_fondo[i] = fondo[i]; }
    s_toco = t; s_elige = -1;
}
int trio_rato(const dedo_t *d)
{
    if (s_elige >= 0 && d->t - s_elige_t > 180) return s_elige;
    if (d->baja && s_elige < 0) {
        s_toco = d->t;
        for (int i = 0; i < 3; i++) if (cerca(d, TX[i], TY[i], 78)) { s_elige = i; s_elige_t = d->t; suena(S_TOQUE); }
        if (s_elige < 0 && cerca(d, CENTRO, 236, 40)) return -1;
    }
    if (d->t - s_toco > OCIO) return -1;
    lienzo_borrar();
    for (int i = 0; i < 3; i++) {
        float k = sinf((d->t + i * 260) / 420.f);
        lienzo_disco(TX[i], TY[i], i == s_elige ? 76 : 70, s_fondo[i]);
        if (s_ic[i]) lienzo_icono(TX[i], TY[i] + 3 * k, s_ic[i], i == s_elige ? 145 : 128, 255);
    }
    lienzo_icono(CENTRO, 236, &I_CASA, 110, 150);
    lienzo_enviar();
    return -2;
}

/* --------------------------------------------------------------- rutina */
#define RETOMA (60 * 60 * 1000)
static int s_cual = -1, s_paso, s_pedida = -1;
static bool s_bien, s_escoge, s_viva, s_sola;    /* s_viva: va por la mitad; s_sola: se retoma sin que la pidan */
static uint32_t s_desde, s_visto;
int rutina_cual(void) { int m = diario_minuto(); return m < 0 ? -1 : m < 14 * 60 ? 0 : 1; }
void rutina_elegir(int c) { s_pedida = c; }
static bool reciente(uint32_t t) { return s_viva && t - s_visto < RETOMA; }
bool rutina_viva(uint32_t t) { return s_sola && reciente(t); }
void rutina_dejar(void) { s_sola = false; }
static void empezar(int c, uint32_t t) { s_cual = c; s_paso = 0; s_escoge = s_bien = false; s_viva = true; s_desde = t; suena(S_HOLA); }
static void rutina_abrir(uint32_t t)
{
    int c = s_pedida >= 0 ? s_pedida : rutina_cual();
    s_toco = t; s_desde = t;
    bool sigue = reciente(t) && (s_pedida < 0 || s_pedida == s_cual);
    s_visto = t; s_pedida = -1; s_sola = true;
    if (sigue) { s_bien = false; return; }
    if (c >= 0) empezar(c, t);
    else { s_escoge = true; s_viva = false; trio_abrir(t, (const icono_t *[]){ NULL, &I_S_SOL, &I_LUNA }, (const uint32_t[]){ 0, 0x5A4410, 0x1E2A54 }); }
}
static fin_t rutina(const dedo_t *d)
{
    uint32_t t = d->t, en = t - s_desde;
    s_visto = t;
    if (s_escoge) { int r = trio_rato(d); if (r > 0) empezar(r - 1, t); else if (r == -1) return E_SALE; return E_SIGUE; }
    const rutina_t *r = &DI.r[s_cual];
    if (s_bien) {                            /* Lolo celebra y pasa al siguiente */
        if (en > 1500) {
            if (++s_paso >= r->n) { s_viva = false; DI.rut[s_cual] = DI.rut[s_cual] ? 2 : 1; return E_GANA; }
            s_bien = false; s_desde = t; en = 0;
        } else {
            adorno_t a[4]; int n = vestir(a, 0, true);
            a[n++] = suelto(CENTRO, 210 - (int)en / 12, 100 + (int)en / 10, en < 1100 ? 255 : 255 - (en - 1100) * 255 / 400, &I_LISTO);
            pantalla_adornos(a, n); pantalla_cuadro(A_FELIZ, en);
            return E_SIGUE;
        }
    }
    if (s_paso >= r->n) s_paso = r->n - 1;   /* papa la acorto mientras tanto */
    if (d->baja && en > 500 && d->y > 290) { s_bien = true; s_desde = t; suena(S_LISTO); pantalla_limpiar(); return E_SIGUE; }
    lienzo_borrar();
    float entra = en < 260 ? en / 260.f : 1, respira = 1 + .03f * sinf(t / 380.f);
    lienzo_disco(CENTRO, 186, 122, s_cual ? 0x1A2246 : 0x3E3012);
    lienzo_icono(CENTRO, 186, PASOS[r->paso[s_paso]], 18200.f / PASOS[r->paso[s_paso]]->lado * (.6f + .4f * entra) * respira, 255 * entra);
    for (int i = 0; i < r->n; i++) { float g = (i - (r->n - 1) / 2.f) * .17f; lienzo_disco(CENTRO + 200 * sinf(g), CENTRO - 200 * cosf(g), i == s_paso ? 9 : 7, i < s_paso ? 0x57D38C : i == s_paso ? 0xFFFFFF : 0x4A4258); }
    lienzo_icono(CENTRO, 380, &I_LISTO, en > 4000 ? 104 + 8 * sinf(t / 200.f) : 100, 255);
    lienzo_enviar();
    return E_SIGUE;
}
const escena_t RUTINA = { rutina_abrir, rutina };

/* ------------------------------------------------------------ disfraces */
int vestir(adorno_t *a, int n, bool cabeza)
{
    if (!cabeza) {}                          /* el aviso de bateria ocupa ese sitio */
    else if (DI.cabeza >= 0) a[n++] = (adorno_t){ 0, DISFRAZ_Y[DI.cabeza], 100, 255, DISFRACES[DI.cabeza], PEGA_CABEZA };
    else a[n++] = (adorno_t){ 0, PLANTA_Y[DI.etapa], 100, 255, PLANTA[DI.etapa], PEGA_CABEZA };
    if (DI.cara >= 0) a[n++] = (adorno_t){ 0, DISFRAZ_Y[DI.cara], 100, 255, DISFRACES[DI.cara], PEGA_CARA };
    return n;
}
static bool s_pinta;
static uint32_t s_luce;
static void disfraz_abrir(uint32_t t) { s_toco = t; s_luce = 0; s_pinta = true; pantalla_limpiar(); }
static fin_t disfraz(const dedo_t *d)
{
    uint32_t t = d->t;
    if (d->baja) {
        s_toco = t;
        int lado = cerca(d, 62, CENTRO, 66) ? 0 : cerca(d, 404, CENTRO, 66) ? 1 : cerca(d, CENTRO, 420, 56) ? 2 : -1;
        if (lado == 2) { suena(S_LISTO); diario_guardar(); return E_SALE; }
        if (lado >= 0) {
            int8_t *p = lado ? &DI.cara : &DI.cabeza; int ini = lado * 4, k = *p < 0 ? ini : *p + 1;
            while (k < ini + 4 && !diario_tiene(k)) k++;
            *p = k < ini + 4 ? k : -1;
            suena_escala(k % 4 * 2); s_luce = t | 1;
        }
    }
    if (t - s_toco > OCIO) { diario_guardar(); return E_SALE; }
    if (s_pinta) {
        s_pinta = false;
        pantalla_boton(62, CENTRO, 46, 0x3A1A2C, DISFRACES[1], 6000 / DISFRACES[1]->lado);
        pantalla_boton(404, CENTRO, 46, 0x3A3018, DISFRACES[4], 7600 / DISFRACES[4]->lado);
        pantalla_boton(CENTRO, 420, 32, 0, &I_LISTO, 78);
    }
    adorno_t a[2]; pantalla_adornos(a, vestir(a, 0, true));
    bool luce = s_luce && (int32_t)(t - s_luce) < 1400;
    pantalla_cuadro(luce ? A_FELIZ : A_REPOSO, luce ? t | 1 : t);
    return E_SIGUE;
}
const escena_t DISFRAZ = { disfraz_abrir, disfraz };

/* ---------------------------------------------------------------- album */
static int s_grande = -1;
static uint32_t s_grande_t;
static void sitio(int i, int *x, int *y)
{
    static const uint8_t FILA[12] = { 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3 }, COL[12] = { 1, 2, 0, 1, 2, 3, 0, 1, 2, 3, 1, 2 };
    *x = 95 + COL[i] * 92; *y = 95 + FILA[i] * 92;
}
static void album_abrir(uint32_t t) { s_toco = t; s_grande = -1; s_pinta = true; suena(S_TOQUE); }
static fin_t album(const dedo_t *d)
{
    int x, y;
    if (d->baja) {
        s_toco = d->t;
        if (s_grande >= 0) { s_grande = -1; s_pinta = true; }
        else for (int i = 0; i < 12; i++) { sitio(i, &x, &y); if (cerca(d, x, y, 46)) { if (DI.stickers >> i & 1) { s_grande = i; s_grande_t = d->t; suena_escala(i); } else suena(S_NO); } }
    }
    if (d->t - s_toco > OCIO) return E_SALE;
    int e = s_grande >= 0 ? d->t - s_grande_t : 0;
    if (!s_pinta && (s_grande < 0 || e > 400)) return E_SIGUE;
    s_pinta = false;
    lienzo_borrar();
    if (s_grande >= 0) { float k = e < 300 ? e / 300.f : 1; lienzo_disco(CENTRO, CENTRO, 90 + 100 * k, FONDO); lienzo_icono(CENTRO, CENTRO, STICKERS[s_grande], 100 + 180 * k, 255); }
    else for (int i = 0; i < 12; i++) {
        bool hay = DI.stickers >> i & 1;
        sitio(i, &x, &y);
        if (!hay) lienzo_disco(x, y, 36, 0x1C1826);
        lienzo_icono(x, y, STICKERS[i], hay ? 108 : 70, hay ? 255 : 38);
    }
    lienzo_enviar();
    return E_SIGUE;
}
const escena_t ALBUM = { album_abrir, album };
