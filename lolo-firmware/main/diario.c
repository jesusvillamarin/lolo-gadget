#include "diario.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "cJSON.h"
#include "esp_log.h"
#include "esp_random.h"
#include "nvs.h"
#include "ajustes.h"
#include "mascota.h"

static const char *TAG = "diario";
#define STICKERS_N 12
#define DISFRACES_N 8
#define AL_DIA 40                            /* cuidados que cuentan por dia: crecer toma semanas, no una tarde */
#define SIN_HORA 240                         /* sin saber la fecha, el limite se renueva tras cuatro horas encendida */
static const uint16_t CRECE[] = { 40, 200, 600 };
static const int8_t DESBLOQUEA[STICKERS_N / 2] = { 2, 7, 0, 5, 3, 6 };      /* uno cada dos stickers; 1 y 4 vienen de regalo */
diario_t DI = { .ver = 2, .cabeza = -1, .cara = -1, .noche = { -1, -1 }, .r = { { -1, 6, { 10, 3, 4, 0, 8, 9 } }, { -1, 6, { 5, 1, 2, 0, 6, 7 } } } };
static bool s_cambio, s_novedad;
static int s_crecio = -1, s_disfraz = -1;

static void cambio(bool novedad) { s_cambio = true; s_novedad |= novedad; }
void diario_avisar(void) { s_novedad = true; }
static bool reloj(struct tm *h) { time_t s = time(NULL); localtime_r(&s, h); return s > 1700000000; }
int diario_minuto(void) { struct tm h; return reloj(&h) ? h.tm_hour * 60 + h.tm_min : -1; }
static int32_t hoy(void) { struct tm h; return reloj(&h) ? (h.tm_year + 1900) * 10000 + (h.tm_mon + 1) * 100 + h.tm_mday : 0; }
void diario_cargar(void)
{
    nvs_handle_t h; diario_t g = DI; size_t n = sizeof g;
    if (nvs_open("mascota", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "diario", &g, &n) == ESP_OK && n && (g.ver == 1 || g.ver == DI.ver)) { if (g.ver == 1) { g.ver = DI.ver; g.regalados = 0; } DI = g; }      /* en la 1 ese byte era relleno */
    nvs_close(h);
}
void diario_guardar(void)
{
    nvs_handle_t h;
    s_cambio = false;
    if (nvs_open("mascota", NVS_READWRITE, &h) != ESP_OK) return;
    esp_err_t e = nvs_set_blob(h, "diario", &DI, sizeof DI);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) ESP_LOGW(TAG, "no se pudo guardar: %s", esp_err_to_name(e));
}
static void nuevo_dia(int32_t d)
{
    ESP_LOGI(TAG, "dia nuevo");
    DI.dia = d; DI.rut[0] = DI.rut[1] = DI.premios = DI.juego = 0; DI.seg = DI.pasos = DI.hoy = DI.perdon = DI.espera = 0;
    cambio(true);
}
static int tope(void) { return DI.limite ? (DI.limite + DI.perdon + (DI.extra_dia && DI.extra_dia == DI.dia ? DI.extra : 0)) * 60 : 0; }
int diario_falta(void) { int m = tope(); return !m ? -1 : DI.seg >= m ? 0 : m - DI.seg; }
bool diario_noche(void)
{
    int m = diario_minuto(), a = DI.noche[0], b = DI.noche[1];
    return m >= 0 && a >= 0 && b >= 0 && a != b && (a < b ? m >= a && m < b : m >= a || m < b);
}
bool diario_descanso(void) { return !diario_falta() || diario_noche(); }
void diario_perdonar(void) { if (!diario_falta()) { DI.perdon += (DI.seg - tope()) / 60 + 10; cambio(true); } }
void diario_rato(uint32_t t, bool jugando)
{
    static uint32_t ult, guardo; static bool descansa;
    int32_t d = hoy();
    if (d && d != DI.dia) { if (DI.dia) nuevo_dia(d); else { DI.dia = d; cambio(true); } }
    if (jugando && t - ult < 3000) { static uint32_t resto; resto += t - ult; if (resto >= 1000) { if (DI.seg < 60000) DI.seg += resto / 1000; resto %= 1000; s_cambio = true; } }
    ult = t;
    static uint32_t minuto;
    if (t - minuto >= 60000) { minuto = t; if (!d && !diario_falta()) { s_cambio = true; if (++DI.espera >= SIN_HORA) nuevo_dia(0); } }
    bool ya = diario_descanso();
    if (ya != descansa) { descansa = ya; s_novedad = true; ESP_LOGI(TAG, "%s", ya ? "a descansar" : "puede jugar"); }
    if (s_cambio && t - guardo > 120000) { guardo = t; diario_guardar(); }
}
void diario_cuidar(int p)
{
    if (DI.hoy >= AL_DIA) return;
    DI.hoy += p; DI.cuidado += p;
    int e = 0;
    while (e < 3 && DI.cuidado >= CRECE[e]) e++;
    if (e > DI.etapa) { s_crecio = DI.etapa = e; ESP_LOGI(TAG, "crecio: etapa %d", e); }
    cambio(s_crecio >= 0);
}
int diario_crecio(void) { int e = s_crecio; s_crecio = -1; return e; }
int diario_cuantos(void) { return __builtin_popcount(DI.stickers); }
static void ganar(int i)
{
    DI.stickers |= 1 << i;
    int n = diario_cuantos(), d = n % 2 ? -1 : DESBLOQUEA[n / 2 - 1];
    if (d >= 0 && !(DI.regalados >> d & 1)) s_disfraz = d;
    cambio(true); diario_guardar();
}
bool diario_regalo(bool disfraz, int n)
{
    if (n < 0 || n >= (disfraz ? DISFRACES_N : STICKERS_N) || (disfraz ? diario_tiene(n) : DI.stickers >> n & 1)) return false;
    if (disfraz) { DI.regalados |= 1 << n; cambio(true); diario_guardar(); } else ganar(n);
    return true;
}
int diario_sticker(void)
{
    int faltan = STICKERS_N - diario_cuantos();
    if (DI.premios >= 2 || !faltan) return -1;
    int k = esp_random() % faltan, i = 0;
    for (;; i++) if (!(DI.stickers >> i & 1) && !k--) break;
    DI.premios++; ganar(i);
    return i;
}
int diario_disfraz(void) { int d = s_disfraz; s_disfraz = -1; return d; }
bool diario_tiene(int d)
{
    if (d == 1 || d == 4 || DI.regalados >> d & 1) return true;
    for (int i = 0, n = diario_cuantos() / 2; i < n; i++) if (DESBLOQUEA[i] == d) return true;
    return false;
}
bool diario_pasos(int n)
{
    int antes = DI.pasos / 100;
    DI.pasos = DI.pasos + n > 60000 ? 60000 : DI.pasos + n;
    cambio(false);
    return DI.pasos / 100 != antes;
}
static int32_t s_avisada[2];
int diario_toca(void)
{
    int m = diario_minuto();
    for (int i = 0; m >= 0 && i < 2; i++) if (DI.r[i].hora >= 0 && m >= DI.r[i].hora && m < DI.r[i].hora + 60 && !DI.rut[i] && s_avisada[i] != hoy()) return i;
    return -1;
}
void diario_avisada(int i) { s_avisada[i] = hoy(); }

/* ------------------------------------------------------------- servidor */
static int entero(const cJSON *j, const char *k, int min, int max, int def)
{
    const cJSON *v = k ? cJSON_GetObjectItem(j, k) : j;
    return cJSON_IsNumber(v) && v->valueint >= min && v->valueint <= max ? v->valueint : def;
}
void diario_plan(const char *json)
{
    cJSON *j = cJSON_Parse(json);
    if (!j) return;
    const cJSON *h = cJSON_GetObjectItem(j, "ahora"); struct tm q_;
    if (cJSON_IsNumber(h) && h->valuedouble > 1700000000 && !reloj(&q_)) settimeofday(&(struct timeval){ .tv_sec = (time_t)h->valuedouble }, NULL);      /* si la de internet no ha llegado */
    diario_t g = DI;
    int a, m, d;
    DI.limite = entero(j, "limite", 0, 180, DI.limite);
    const char *dia = cJSON_GetStringValue(cJSON_GetObjectItem(j, "dia"));
    DI.extra = entero(j, "extra", 0, 600, 0);
    DI.extra_dia = dia && sscanf(dia, "%4d-%2d-%2d", &a, &m, &d) == 3 ? a * 10000 + m * 100 + d : 0;
    const cJSON *n = cJSON_GetObjectItem(j, "noche"), *r = cJSON_GetObjectItem(j, "rutinas");
    DI.noche[0] = entero(cJSON_GetArrayItem(n, 0), NULL, 0, 1439, -1); DI.noche[1] = entero(cJSON_GetArrayItem(n, 1), NULL, 0, 1439, -1);
    for (int i = 0; i < 2; i++) {
        const cJSON *q = cJSON_GetArrayItem(r, i), *p = cJSON_GetObjectItem(q, "pasos"), *x;
        rutina_t z; memset(&z, 0, sizeof z);      /* tambien el relleno: abajo se compara entera */
        z.hora = entero(q, "hora", 0, 1439, -1);
        cJSON_ArrayForEach(x, p) { int v = entero(x, NULL, 0, 11, -1); if (v >= 0 && z.n < 6) z.paso[z.n++] = v; }
        if (z.n) DI.r[i] = z;
    }
    cJSON_Delete(j);
    if (memcmp(&g, &DI, sizeof g)) { ESP_LOGI(TAG, "plan nuevo: limite %d, extra %d, noche %d a %d", DI.limite, DI.extra, DI.noche[0], DI.noche[1]); cambio(true); diario_guardar(); }
}
bool diario_novedad(void) { bool n = s_novedad; s_novedad = false; return n; }
void diario_contar(char *o, size_t n, bool juguete)
{
    int v[3], dis = 0; char dia[16] = "";
    for (int i = 0; i < DISFRACES_N; i++) dis |= diario_tiene(i) << i;
    mascota_valores(v);
    if (DI.dia) snprintf(dia, sizeof dia, "%04d-%02d-%02d", (int)(DI.dia / 10000) % 10000, (int)(DI.dia / 100 % 100), (int)(DI.dia % 100));
    snprintf(o, n, "{\"t\":\"estado\",\"juguete\":%d,\"bat\":%d,\"carga\":%d,\"dia\":\"%s\",\"min\":%d,\"tope\":%d,\"pasos\":%d,\"etapa\":%d,\"cuidado\":%lu,\"comida\":%d,\"animo\":%d,\"sueno\":%d,\"rut\":[%d,%d],\"stickers\":%d,"
                   "\"vol\":%d,\"bri\":%d,\"voz\":%d,\"largo\":%d,\"mic\":%d,\"dormir\":%d,\"boton\":%d,\"stk\":%d,\"dis\":%d}",
             juguete, lolo_bateria(), lolo_cargando(), dia, DI.seg / 60, !diario_falta(), DI.pasos, DI.etapa, (unsigned long)DI.cuidado, v[0], v[1], v[2], !!DI.rut[0], !!DI.rut[1], diario_cuantos(),
             AJ.vol, AJ.brillo, AJ.voz, AJ.largo, AJ.mic, AJ.dormir, AJ.boton, DI.stickers, dis);
}
