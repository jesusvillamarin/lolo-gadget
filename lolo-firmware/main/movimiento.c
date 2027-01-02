#include "movimiento.h"
#include <math.h>
#include <stddef.h>

typedef struct { float x, y, z; } v3;
static v3 s_g, s_lenta, s_quieta, s_centro;  /* gravedad rapida, lenta, la del ultimo reposo y la de "derecha" */
static bool s_hay, s_reposo, s_armada, s_lev, s_agi, s_tanda, s_abajo;
static uint32_t s_t, s_movio, s_golpe, s_salio, s_sacudon, s_volteo, s_levanto;
static int s_vista;
static float s_sacude, s_mx, s_my, s_fuerza;
static float s_peso = 1, s_onda, s_ritmo;    /* pasos: el peso medio, su sube y baja, y cada cuanto llegan */
static uint32_t s_paso;
static bool s_arriba;
static int s_seguidos, s_pasos;
/* Caminar hace subir y bajar el peso a ritmo parejo. Los primeros seis pasos seguidos se cuentan juntos: asi un
 * movimiento suelto no suma. Sirve igual leyendo cada 40 ms que cada 100, con la pantalla apagada. */
static void contar_pasos(uint32_t t, float peso, float dt)
{
    s_peso += (peso - s_peso) * dt / (800 + dt);
    s_onda += (peso - s_peso - s_onda) * dt / (50 + dt);
    if (s_arriba) { if (s_onda < -.02f) s_arriba = false; }
    else if (s_onda > .06f) {
        float cada = t - s_paso;
        s_arriba = true; s_paso = t;
        if (cada < 250 || cada > 1100 || s_sacude > 60 || (s_ritmo && fabsf(cada - s_ritmo) > s_ritmo * .45f)) { s_seguidos = 0; s_ritmo = 0; return; }
        s_ritmo = s_ritmo ? s_ritmo + (cada - s_ritmo) * .3f : cada;
        if (++s_seguidos == 6) s_pasos += 6; else if (s_seguidos > 6) s_pasos++;
    }
}

static float largo(v3 a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }
static v3 resta(v3 a, v3 b) { return (v3){ a.x - b.x, a.y - b.y, a.z - b.z }; }
static void acerca(v3 *a, v3 b, float k) { a->x += (b.x - a->x) * k; a->y += (b.y - a->y) * k; a->z += (b.z - a->z) * k; }
static float coseno(v3 a, v3 b) { float n = largo(a) * largo(b); return n > .01f ? (a.x * b.x + a.y * b.y + a.z * b.z) / n : 1; }
static float limita(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }

void mov_dato(uint32_t t, float x, float y, float z)
{
    v3 a = { x, y, z };
    if (!s_hay) { s_hay = true; s_g = s_lenta = s_quieta = s_centro = a; s_t = s_movio = s_golpe = s_volteo = t; s_sacudon = s_levanto = t - 5000; return; }
    float dt = (int32_t)(t - s_t); s_t = t;
    if (dt <= 0) return;
    if (dt > 200) dt = 200;
    float brusca = largo(resta(a, s_g)), peso = fabsf(largo(a) - 1);      /* al girarla el peso no cambia; al agitarla si */
    acerca(&s_g, a, dt / (120 + dt));
    float fuerza = largo(resta(a, s_lenta));             /* cuanto se aparta de la gravedad: mover, golpear, agitar */
    acerca(&s_lenta, a, dt / (500 + dt));
    if (fuerza > .35f) s_golpe = t;
    s_fuerza *= expf(-dt / 150); if (fuerza > s_fuerza) s_fuerza = fuerza;
    contar_pasos(t, largo(a), dt);

    /* Agitar es mucha fuerza sostenida: un golpe es una sola lectura y caminar no llega a tanto.
     * Cuenta una vez por tanda: a quien trota con ella en el bolsillo no lo molesta todo el camino. */
    bool sacudon = brusca > .75f && peso > .6f;
    s_sacude = s_sacude * expf(-dt / 400) + (sacudon ? dt : 0);
    if (sacudon) s_sacudon = t;
    else if (t - s_sacudon > 1000) s_tanda = false;
    if (s_sacude > 150 && !s_tanda) { s_agi = s_tanda = true; }

    /* Levantar: de quieta a mirando a alguien. En un bolsillo que camina nunca llega a estar quieta. */
    if (fuerza > .06f) {
        if (s_reposo) { s_reposo = false; s_armada = true; s_salio = t; }
        s_movio = t;
    } else if (t - s_movio > 1500) { s_reposo = true; s_armada = false; s_quieta = s_g; }
    if (s_armada && t - s_salio > 3000) s_armada = false;
    s_vista = s_armada && brusca < .3f && peso < .25f && s_g.z > .25f && coseno(s_g, s_quieta) < .97f ? s_vista + 1 : 0;      /* 14 grados */
    if (s_vista >= 2) { s_lev = true; s_levanto = t; s_armada = false; s_vista = 0; }

    bool cae = s_g.z < -.8f && brusca < .2f;
    if (s_abajo ? s_g.z < -.5f : !cae) s_volteo = t;
    if (t - s_volteo > (s_abajo ? 200 : 700)) {
        s_abajo = !s_abajo; s_volteo = t;
        if (!s_abajo && t - s_levanto > 1500) { s_armada = true; s_salio = t; s_quieta = (v3){ 0, 0, -1 }; }           /* voltearla tambien es levantarla */
    }

    /* Mirada: la diferencia con la posicion habitual, que se va acomodando sola. */
    acerca(&s_centro, s_g, dt / (6000 + dt));
    v3 d = resta(s_g, s_centro);
    float l = largo(d);
    if (l > .5f) acerca(&s_centro, s_g, 1 - .5f / l);
    d = resta(s_g, s_centro);
    float k = dt / (90 + dt), quiere = fuerza > .6f ? 0 : 1;
    s_mx += (limita(-d.x / .4f) * quiere - s_mx) * k;
    s_my += (limita(d.y / .4f) * quiere - s_my) * k;
}
bool mov_levantada(void) { bool r = s_lev; s_lev = false; return r; }
bool mov_agitada(void) { bool r = s_agi; s_agi = false; return r; }
bool mov_sacudiendo(void) { return s_tanda && s_sacude > 90; }
bool mov_boca_abajo(void) { return s_abajo; }
bool mov_calmada(void) { return !s_hay || s_t - s_golpe > 1000; }
float mov_fuerza(void) { return s_fuerza; }
int mov_pasos(void) { int n = s_pasos; s_pasos = 0; return n; }
void mov_mirar(float *x, float *y) { *x = s_mx; *y = s_my; }
void mov_centrar(void) { s_centro = s_g; s_mx = s_my = 0; }
void mov_olvidar(void) { s_armada = s_reposo = s_lev = s_agi = false; s_sacude = 0; s_movio = s_t; }

#ifdef ESP_PLATFORM
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "servidor_local.h"               /* solo por las marcas PRUEBA_ */
static const char *TAG = "movimiento";
static i2c_master_dev_handle_t s_dev;
static bool leer(uint8_t r, uint8_t *d, size_t n) { return i2c_master_transmit_receive(s_dev, &r, 1, d, n, 20) == ESP_OK; }
static bool escribir(uint8_t r, uint8_t v) { return i2c_master_transmit(s_dev, (uint8_t[]){ r, v }, 2, 20) == ESP_OK; }
static bool configurar(void)
{
    uint8_t id = 0;
    if (!leer(0x00, &id, 1) || id != 5 || !escribir(0x60, 0xB0)) return false;                 /* borra lo que tuviera */
    vTaskDelay(pdMS_TO_TICKS(20));
    /* Direcciones seguidas y byte bajo primero; +-8 g a 128 Hz en bajo consumo; solo acelerometro, sin interrupciones. */
    return escribir(0x02, 0x40) && escribir(0x03, 0x2C) && escribir(0x08, 0x21);
}
bool mov_iniciar(void *bus)
{
    const i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x6B, .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(bus, &c, &s_dev) != ESP_OK) { s_dev = NULL; return false; }
    if (configurar()) return true;
    ESP_LOGW(TAG, "el sensor no responde");
    i2c_master_bus_rm_device(s_dev); s_dev = NULL;
    return false;
}
void mov_rato(uint32_t t)
{
    static int fallas; static uint32_t espera;
    if (!s_dev || (int32_t)(t - espera) < 0) return;
    uint8_t d[6];
    if (!leer(0x35, d, 6)) {
        if (++fallas >= 10) { fallas = 0; espera = t + 5000; ESP_LOGW(TAG, "sin lecturas; lo reinicio %s", configurar() ? "y responde" : "sin exito"); }
        return;
    }
    fallas = 0;
    float v[3];
    for (int i = 0; i < 3; i++) v[i] = (int16_t)(d[2 * i] | d[2 * i + 1] << 8) / 4096.f;
    if (!v[0] && !v[1] && !v[2]) return;                 /* aun sin la primera medida */
#ifdef PRUEBA_MOV
    static uint32_t tl; if (t - tl > 400) { tl = t; ESP_LOGI(TAG, "der %.2f arr %.2f fre %.2f | mira %.2f %.2f | abajo %d reposo %d calma %d", -v[1], v[0], v[2], s_mx, s_my, s_abajo, s_reposo, mov_calmada()); }
#endif
    mov_dato(t, -v[1], v[0], v[2]);                      /* en esta placa el eje X del sensor apunta arriba de la pantalla */
}
#endif
