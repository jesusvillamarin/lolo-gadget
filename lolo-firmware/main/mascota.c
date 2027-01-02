/* Lolo como mascota: comer, mimos, siesta, repetir lo que oye, y la puerta a los juegos y a la mochila. */
#include "mascota.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "ajustes.h"
#include "diario.h"
#include "escenas.h"
#include "iconos.h"
#include "movimiento.h"
#include "sonidos.h"
#include "voz.h"

static const char *TAG = "mascota";
#define CENTRO (LADO / 2)
#define N(a) ((int)(sizeof(a) / sizeof *(a)))
#define BOCA_Y 348
#define BOSTEZA_A 120                        /* segundos antes de que se acabe el tiempo */
typedef enum { C_COMIDA, C_ANIMO, C_SUENO, C_TOTAL, B_MOCHILA = C_TOTAL, B_SOBRE, B_TOTAL } cosa_t;
typedef enum { X_NADA, X_COME, X_NO, X_MIMO, X_RISA, X_MAREO, X_SIESTA, X_OYE, X_REPITE, X_GANA, X_MENU, X_ESCENA, X_PREMIO, X_CARTA, X_BOSTEZA, X_DESCANSA } accion_t;
static const struct { int x, y, r, ini, total; uint32_t rgb, fondo; const icono_t *ic; } B[B_TOTAL] = {
    [C_COMIDA] = { 70, 233, 34, 220, 100, 0xFF4B5C, 0x3A1A24, &I_MANZANA },
    [C_ANIMO] = { 396, 233, 34, 40, 100, 0xFFD23A, 0x3A3018, &I_PELOTA },
    [C_SUENO] = { 233, 412, 27, 150, 60, 0x8FB4FF, 0x1E2A44, &I_LUNA },
    [B_MOCHILA] = { 94, 128, 28, 0, 0, 0, 0x2C2048, &I_MOCHILA },
    [B_SOBRE] = { 372, 128, 28, 0, 0, 0, 0x3A1A34, &I_SOBRE },
};
static struct { uint8_t ver; float v[C_TOTAL]; int64_t hora; } D = { 1, { 80, 80, 80 }, 0 };
static accion_t s_x;
static uint32_t s_t0, s_cambio, s_guardo, s_mimo, s_saludo;
static bool s_todo = true, s_ausente = true;
static int s_lleno[C_TOTAL], s_bocado;
static struct { int x, y; uint32_t t; } s_co[6];    /* corazones */
static const escena_t *s_escena;
static const escena_t *s_menu[3];
static struct { const icono_t *ic; } s_premio[6];    /* por mostrar, del primero al ultimo; NULL = le crecio la planta */
static int s_npremios;

/* ------------------------------------------------------------- cuidados */
static uint32_t ahora(void) { return esp_timer_get_time() / 1000; }
static float limita(float v, float min) { return v < min ? min : v > 100 ? 100 : v; }
static int64_t reloj(void) { time_t s = time(NULL); return s > 1700000000 ? s : 0; }
void mascota_guardar(void)
{
    nvs_handle_t h;
    s_cambio = 0;
    D.hora = reloj();
    diario_guardar();
    if (nvs_open("mascota", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, "v1", &D, sizeof D) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}
void mascota_cargar(void)
{
    diario_cargar();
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

void mascota_valores(int v[3]) { for (int i = 0; i < C_TOTAL; i++) v[i] = lroundf(D.v[i]); }

/* --------------------------------------------------------------- dibujo */
static void corazon(uint32_t t, int x, int y)
{
    int k = 0;
    for (int i = 1; i < N(s_co); i++) if (!s_co[i].t || (s_co[k].t && t - s_co[i].t > t - s_co[k].t)) k = i;
    s_co[k].x = x < 150 ? 150 : x > 316 ? 316 : x; s_co[k].y = y < 110 ? 110 : y; s_co[k].t = t | 1;
}
static bool tapa(accion_t x) { return x == X_MENU || x == X_ESCENA; }      /* lo que ocupa toda la pantalla */
static void empezar(accion_t x, uint32_t t)
{
    if (x != s_x) ESP_LOGI(TAG, "accion %d -> %d", s_x, x);
    if (tapa(s_x) || (s_x == X_DESCANSA) != (x == X_DESCANSA)) s_todo = true;
    s_x = x; s_t0 = t;
}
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
static void borrar_boton(int i) { lienzo_disco(B[i].x, B[i].y, B[i].r + 2, 0); pantalla_boton(B[i].x, B[i].y, B[i].r + 2, 0, &I_ZETA, 0); }
static void botones(uint32_t t, bool ya)
{
    static uint32_t tp; static bool latia[B_TOTAL], sobre;
    bool turno = t - tp > 90, descansa = s_x == X_DESCANSA, hay = voz_carta() != CARTA_NO;
    int cual = rutina_cual();
    if (turno) tp = t;
    for (int i = 0; i < B_TOTAL; i++) {
        if (descansa && i < C_TOTAL) continue;
        if (i == B_SOBRE && !hay) { if (sobre && !ya) borrar_boton(i); continue; }
        bool late = s_x == X_NADA && (i < C_TOTAL ? D.v[i] < 30 : i == B_SOBRE ? voz_carta() == CARTA_NUEVA : cual >= 0 && DI.r[cual].hora >= 0 && !DI.rut[cual] && diario_minuto() >= DI.r[cual].hora);
        late |= descansa && i == B_SOBRE && voz_carta() == CARTA_NUEVA;
        if (ya || (late && turno) || (!late && latia[i]) || (i == B_SOBRE && !sobre)) pantalla_boton(B[i].x, B[i].y, B[i].r, B[i].fondo, B[i].ic, late ? 100 + 14 * sinf(t / 160.f) : 100);
        latia[i] = late;
    }
    sobre = hay;
}
/* Con poca bateria lo dice arriba, en el sitio del sombrero. */
static bool s_baja;
static void bateria(uint32_t t, bool ya)
{
    static uint32_t tb, pinta; static int b = -1;
    if (ya || t - tb > 30000) {
        int antes = b;
        tb = t; b = lolo_bateria();
        s_baja = b >= 0 && b <= 15 && !lolo_cargando();
        if (!s_baja) b = -1;
        if (b != antes || ya) pinta = t | 1;
    }
    if (!pinta || (int32_t)(t - pinta) < 200) return;   /* primero se quita el sombrero y se borra su sitio */
    pinta = 0;
    char s[24] = "";
    if (s_baja) { snprintf(s, sizeof s, "Batería %d%%", b); pantalla_texto(48, s, fuente_texto(), 0xFF6A6A); }
}

/* ------------------------------------------------------- juegos y premios */
static void entrar(const escena_t *e, uint32_t t) { s_escena = e; empezar(X_ESCENA, t); pantalla_adornos(NULL, 0); e->abrir(t); }
static void menu(uint32_t t, bool mochila)
{
    static const icono_t *const JUEGO[] = { &I_BURBUJAS, &I_ESTATUA, &I_RESPIRA }, *const COSA[] = { &I_RUTINA, &I_DISFRAZ, &I_ALBUM };
    static const uint32_t F1[] = { 0x17385C, 0x4A1A38, 0x16453A }, F2[] = { 0x16453A, 0x4A1A38, 0x4A3A10 };
    static const escena_t *const A[2][3] = { { &BURBUJAS, &ESTATUAS, &RESPIRAR }, { &RUTINA, &DISFRAZ, &ALBUM } };
    memcpy(s_menu, A[mochila], sizeof s_menu);
    empezar(X_MENU, t); pantalla_adornos(NULL, 0); trio_abrir(t, mochila ? COSA : JUEGO, mochila ? F2 : F1); suena(S_TOQUE);
}
static void premiar(const icono_t *ic) { if (s_npremios < N(s_premio)) s_premio[s_npremios++].ic = ic; }
static void sticker(void)
{
    int k = diario_sticker(), d;
    if (k >= 0) premiar(STICKERS[k]);
    if ((d = diario_disfraz()) >= 0) premiar(DISFRACES[d]);
}
void mascota_regalo(bool disfraz, int n)
{
    if (!diario_regalo(disfraz, n)) return;
    premiar(disfraz ? DISFRACES[n] : STICKERS[n]);
    int d = diario_disfraz();
    if (d >= 0) premiar(DISFRACES[d]);
}
/* Lo que se gano queda en la cola; X_NADA la va mostrando. */
static void gano(uint32_t t)
{
    const escena_t *e = s_escena;
    if (e == &RESPIRAR) { sumar(C_ANIMO, 15); diario_cuidar(3); empezar(X_MIMO, t); s_mimo = t + 1500; corazon(t, CENTRO, 190); suena(S_RICO); return; }
    if (e == &DIBUJO) { empezar(X_MIMO, t); s_mimo = t + 800; corazon(t, CENTRO, 190); return; }
    empezar(X_GANA, t); suena(S_FIESTA);
    if (e == &RUTINA) {
        sumar(C_ANIMO, 20); diario_cuidar(8);
        if (DI.rut[0] == 1 || DI.rut[1] == 1) { sticker(); for (int i = 0; i < 2; i++) if (DI.rut[i]) DI.rut[i] = 2; }      /* repetirla no da otro */
        diario_guardar();
        return;
    }
    sumar(C_ANIMO, 30); sumar(C_SUENO, -4); diario_cuidar(4);
    if (!DI.juego) { DI.juego = 1; sticker(); }
}

/* --------------------------------------------------------------- manejo */
void mascota_abrir(uint32_t t)
{
    s_x = X_NADA; s_t0 = t; s_todo = true; s_bocado = 0; memset(s_co, 0, sizeof s_co); pantalla_adornos(NULL, 0);
    int r = diario_toca();
    if (r >= 0) { rutina_elegir(r); diario_avisada(r); }
    if (r >= 0 || rutina_viva(t)) { entrar(&RUTINA, t); return; }
    if (!s_saludo || t - s_saludo > 30000) s_saludo = (t + 250) | 1;      /* cuando el altavoz ya desperto */
}
bool mascota_llama(void) { return diario_toca() >= 0; }
bool mascota_ocupada(void) { return s_x != X_NADA && s_x != X_DESCANSA && !(s_x == X_ESCENA && s_escena == &RUTINA); }
bool mascota_juega(void) { return s_x != X_DESCANSA && s_x != X_CARTA && !(s_x == X_ESCENA && (s_escena == &RUTINA || s_escena == &DIBUJO)); }
bool mascota_atras(void) { if (!tapa(s_x)) return false; if (s_escena == &RUTINA) rutina_dejar(); else if (s_escena == &DISFRAZ) diario_guardar(); empezar(X_NADA, esp_timer_get_time() / 1000); suena(S_CALLA); return true; }
void mascota_callar(void) { if (s_x == X_OYE || s_x == X_REPITE || s_x == X_CARTA) { voz_cancelar(); s_x = X_NADA; } }
void mascota_hablar(bool si)
{
    if (si && !tapa(s_x) && s_x != X_DESCANSA && s_x != X_PREMIO) { voz_cancelar(); if (voz_eco()) empezar(X_OYE, ahora()); }
    else if (!si && s_x == X_OYE) { voz_soltar(); empezar(X_REPITE, ahora()); sumar(C_ANIMO, 2); diario_cuidar(1); }
}
void mascota_agitada(void)
{
    if (tapa(s_x) || s_x == X_OYE || s_x == X_REPITE || s_x == X_CARTA || s_x == X_DESCANSA || s_x == X_PREMIO) return;
    empezar(X_MAREO, ahora()); s_mimo = 0; sumar(C_ANIMO, 3); suena(S_MAREO);
}
static void tocar(int i, uint32_t t)
{
    if (i == C_COMIDA) { if (D.v[i] > 94) { empezar(X_NO, t); suena(S_NO); } else { empezar(X_COME, t); s_bocado = 0; } }
    else if (i == C_ANIMO) menu(t, false);
    else if (i == C_SUENO) { empezar(X_SIESTA, t); suena(S_CUNA); diario_cuidar(2); }
    else if (i == B_MOCHILA) { if (s_x == X_DESCANSA) entrar(&RUTINA, t); else menu(t, true); }
    else if (voz_carta_dibujo()) entrar(&DIBUJO, t);
    else if (voz_carta() != CARTA_NO && voz_carta_oir()) empezar(X_CARTA, t);
}
static void dedo(uint32_t t, bool toca, int x, int y)
{
    static bool antes, cara; static int ux, uy, corre, n; static uint32_t tt;
    bool baja = toca && !antes, libre = (s_x == X_NADA || s_x == X_MIMO || s_x == X_RISA || s_x == X_NO || s_x == X_GANA || s_x == X_BOSTEZA) && !diario_descanso();      /* con el tiempo cumplido no se encadena nada mas */
    if (s_x == X_SIESTA && baja) { empezar(X_NADA, t); suena(S_HOLA); }
    else if (s_x == X_CARTA && baja) { voz_cancelar(); empezar(X_NADA, t); }
    else if (baja && (libre || s_x == X_DESCANSA)) {
        tt = t; ux = x; uy = y; corre = n = 0; cara = libre && abs(x - CENTRO) < 112 && y > 66 && y < 372;
        int k = -1, mejor = 58 * 58;
        for (int i = s_x == X_DESCANSA ? C_TOTAL : 0; !cara && i < B_TOTAL; i++) { int dx = x - B[i].x, dy = y - B[i].y, d = dx * dx + dy * dy; if (d < mejor) { mejor = d; k = i; } }
        if (k >= 0) tocar(k, t);
    } else if (baja) cara = false;
    else if (toca && cara && libre) {
        corre += abs(x - ux) + abs(y - uy); ux = x; uy = y;
        if (corre > 80) {
            corre = 0; s_mimo = t; sumar(C_ANIMO, 1.5f); corazon(t, x, y - 20);
            if (s_x != X_MIMO) { empezar(X_MIMO, t); diario_cuidar(1); }
            if (n++ % 3 == 0) suena(S_RONRON);
        }
    } else if (!toca && antes && cara && libre && s_x != X_MIMO && t - tt < 600) { empezar(X_RISA, t); sumar(C_ANIMO, 1); corazon(t, CENTRO + 50, 170); suena(S_RISA); }
    antes = toca;
}
/* Lo que pasa solo cuando no esta haciendo nada. */
static void sola(uint32_t t)
{
    static bool bostezo; static uint32_t carta;
    int falta = diario_falta(), pasos = mov_pasos(), miles = DI.pasos / 1000;
    if (pasos && diario_pasos(pasos)) {      /* pasear le da energia */
        sumar(C_SUENO, 3); diario_cuidar(1);
        if (s_x == X_NADA) { suena(S_PASOS); corazon(t, CENTRO, 200); }
        if (DI.pasos / 1000 != miles) sticker();
    }
    if (s_x != X_NADA) return;
    if (diario_crecio() >= 0) premiar(NULL);
    if (s_npremios) { empezar(X_PREMIO, t); suena(S_FIESTA); return; }
    if (diario_descanso()) { empezar(X_DESCANSA, t); suena(S_BOSTEZO); return; }
    if (falta < 0 || falta > BOSTEZA_A) bostezo = false;
    else if (!bostezo) { bostezo = true; empezar(X_BOSTEZA, t); suena(S_BOSTEZO); return; }
    if (voz_carta() != CARTA_NUEVA) carta = 0;
    else if (t - s_t0 > 1500 && (!carta || t - carta > 45000)) { carta = t | 1; suena(S_CORREO); }
}
bool mascota_rato(uint32_t t, bool toca, int x, int y)
{
    static bool antes;
    dedo_t d = { t, toca, toca && !antes, x, y }; antes = toca;
    if (s_x == X_MENU) {
        int r = trio_rato(&d);
        if (r >= 0) entrar(s_menu[r], t); else if (r == -1) empezar(X_NADA, t);
        if (tapa(s_x)) return false;
    }
    if (s_x == X_ESCENA) {
        fin_t f = s_escena->rato(&d);
        if (f == E_SIGUE) return false;
        pantalla_adornos(NULL, 0);
        if (f == E_GANA) gano(t); else empezar(X_NADA, t);
    }
    dedo(t, toca, x, y);
    if (tapa(s_x)) return false;
    sola(t);
    uint32_t en = t - s_t0;
    if (s_saludo && (int32_t)(t - s_saludo) >= 0 && t - s_saludo < 1000 && (s_x == X_NADA || s_x == X_DESCANSA)) { if (voz_carta() == CARTA_NUEVA) suena(S_CORREO); else if (s_x == X_NADA) suena(S_HOLA); s_saludo = (t - 1000) | 1; }
    if (s_x == X_COME) {
        int b = en < 900 ? 0 : en < 1600 ? 1 : en < 2300 ? 2 : 3;
        if (b > s_bocado) { s_bocado = b; suena(S_MORDISCO); }
        if (en > 3000) { sumar(C_COMIDA, 25); diario_cuidar(3); empezar(X_RISA, t); corazon(t, CENTRO + 40, 170); suena(S_RICO); }
    }
    else if (s_x == X_NO && en > 900) empezar(X_NADA, t);
    else if (s_x == X_MIMO && (int32_t)(t - s_mimo) > 1200) empezar(X_NADA, t);
    else if (s_x == X_RISA && en > 1500) empezar(X_NADA, t);
    else if (s_x == X_MAREO) { if (mov_sacudiendo() && en < 6000) s_mimo = en; if (en > s_mimo + 2200) empezar(X_NADA, t); }
    else if (s_x == X_GANA && en > 3000) empezar(X_NADA, t);
    else if (s_x == X_BOSTEZA && en > 2600) empezar(X_NADA, t);
    else if (s_x == X_PREMIO && en > 2800) { memmove(s_premio, s_premio + 1, sizeof s_premio - sizeof *s_premio); s_npremios--; empezar(X_NADA, t); }
    else if (s_x == X_OYE && en > 12000) mascota_hablar(false);
    else if (s_x == X_REPITE && voz_estado() == VOZ_NADA) empezar(X_NADA, t);
    else if (s_x == X_CARTA && voz_estado() == VOZ_NADA) { empezar(X_MIMO, t); s_mimo = t + 800; corazon(t, CENTRO, 190); }
    else if (s_x == X_SIESTA && en > 9000) { empezar(X_NADA, t); return true; }
    else if (s_x == X_DESCANSA && !diario_descanso()) { empezar(X_NADA, t); suena(S_HOLA); }
    else if (s_x == X_DESCANSA && en > 15000 && !toca) { s_t0 = t; return true; }
    en = t - s_t0;

    bool ya = s_todo;
    if (ya) { s_todo = false; pantalla_limpiar(); }
    if (s_x != X_DESCANSA) orilla(ya);
    botones(t, ya); bateria(t, ya);

    adorno_t a[10]; int n = vestir(a, 0, !s_baja);
    if (s_x == X_COME && s_bocado < 3) {
        static const icono_t *const P[] = { &I_MANZANA, &I_MANZANA1, &I_MANZANA2 };
        float k = en > 500 ? 1 : en / 500.f;
        a[n++] = suelto(150 + (CENTRO - 150) * k, 250 + (BOCA_Y - 250) * k, 100, 255, P[s_bocado]);
    }
    for (int i = 0; i < N(s_co); i++) if (s_co[i].t) {
        int e = t - s_co[i].t;
        if (e > 1300) s_co[i].t = 0;
        else if (n < N(a)) a[n++] = suelto(s_co[i].x + 8 * sinf(e / 180.f), s_co[i].y - e / 22, e < 200 ? 50 + e / 4 : 100, e < 800 ? 255 : 255 - (e - 800) * 255 / 500, &I_CORAZON);
    }
    if (s_x == X_CARTA && en / 900 * 900 + 40 > en) corazon(t, 180 + en / 900 % 3 * 55, 210);
    if (s_x == X_DESCANSA || s_x == X_SIESTA) for (int i = 0; i < 2 && n < N(a); i++) { int e = (en + i * 1300) % 2600; a[n++] = suelto(290 + e / 90, 200 - e / 24, 60 + e / 26, e < 1900 ? 255 : 255 - (e - 1900) * 255 / 700, &I_ZETA); }
    if (s_x == X_GANA) for (int i = 0; i < 3 && n < N(a); i++) a[n++] = suelto(160 + i * 73, 120 + 22 * sinf(en / 170.f + i * 2), 90 + 15 * sinf(en / 120.f + i), 255, &I_ESTRELLA);
    if (s_x == X_PREMIO) {
        const icono_t *ic = s_premio[0].ic;
        float k = en < 450 ? en / 450.f : 1; k = k * (1.25f - .25f * k);
        for (int i = 0; i < 4 && n < N(a) - 1; i++) { float g = en / 700.f + i * 1.571f; a[n++] = suelto(CENTRO + 88 * cosf(g), 215 + 78 * sinf(g), 80, 255, &I_ESTRELLA); }
        if (ic) a[n++] = suelto(CENTRO, 215, 15000 * k / ic->lado, 255, ic);
    }
    pantalla_adornos(a, n);

    static const anim_t A[] = { [X_NADA] = A_REPOSO, [X_COME] = A_COME, [X_MIMO] = A_MIMO, [X_RISA] = A_FELIZ, [X_MAREO] = A_MAREO, [X_SIESTA] = A_DUERME, [X_OYE] = A_ESCUCHA, [X_REPITE] = A_HABLA, [X_GANA] = A_FELIZ,
        [X_PREMIO] = A_FELIZ, [X_CARTA] = A_HABLA, [X_BOSTEZA] = A_DUERME, [X_DESCANSA] = A_DUERME };
    bool triste = false;
    for (int i = 0; i < C_TOTAL; i++) triste |= D.v[i] < 25;
    float mx = 0, my = 0;
    const float gira = DI.cara < 0 ? 1 : DI.cara == 6 ? .33f : .5f;      /* las gafas son planas: si la cara gira mas, un lente queda en el aire */
    if (s_x == X_NO) pantalla_mirada(.9f * gira * sinf(en / 75.f), 0);
    else if (s_x != X_NADA) pantalla_cuadro(A[s_x], en);
    else if (triste) pantalla_cuadro(A_TRISTE, en);
    else if (mov_mirar(&mx, &my), mx * mx + my * my > .03f) pantalla_mirada(mx * gira, my);
    else pantalla_cuadro(A_REPOSO, en);
    return false;
}
