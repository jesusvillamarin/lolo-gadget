/* Lolo: cara, botones, tacto y Wi-Fi. La voz esta en voz.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ajustes.h"
#include "candado.h"
#include "mascota.h"
#include "movimiento.h"
#include "pantalla.h"
#include "red.h"
#include "voz.h"
#include "hal/usb_serial_jtag_ll.h"
#include "servidor_local.h"

static const char *TAG = "lolo";
#define B_HABLAR GPIO_NUM_3         /* superior: en alto mientras se presiona */
#define B_DORMIR GPIO_NUM_0         /* inferior: en bajo mientras se presiona */
#define Y_ARRIBA 48
#define Y_ABAJO 402
#define APAGA_A_LOS (5 * 60 * 1000)     /* pantalla apagada tras dormirse: enchufada */
#define APAGA_BATERIA (15 * 1000)       /* y con bateria */
#define MIRON_DUERME (10 * 1000)        /* si desperto por moverse y nadie la toca, vuelve a dormir */
#define DEDO_DESPIERTA 600              /* con la pantalla apagada un roce no la enciende: hay que dejar el dedo */
#define CALLADA_ENVIA 5000              /* boton de un toque: si hablo y se callo, se envia sola */
#define CALLADA_CIERRA 8000             /* y si nadie hablo (se presiono sin querer), deja de escuchar */
#define QUIETA_A_LOS (15 * 1000)        /* con bateria, baja el brillo y el ritmo */
typedef enum { M_REPOSO, M_ESCUCHA, M_PIENSA, M_HABLA, M_FELIZ, M_DUERME, M_RED, M_AJUSTES, M_ENLACE, M_MAREO, M_NOTA, M_MASCOTA, M_CLAVE } modo_t;

static modo_t s_modo;
static uint32_t s_desde, s_uso, s_aviso_hasta, s_vol_hasta;
static bool s_apagada, s_usb = true;
static bool s_por_mover, s_abajo, s_mirando;        /* la desperto un movimiento, esta boca abajo, sigue una inclinacion */
static char s_notas[4][160];            /* avisos que llegaron boca abajo, para mostrarlos al voltearla */
static int s_nnotas, s_nota;
static pide_t s_clave;                  /* para que se pide el PIN; PIDE_NADA = para salir del modo mascota */
static int s_ahorro;                    /* 0 despierta, 1 quieta, 2 pantalla apagada */
static uint32_t s_prende;               /* cuando mostrar la pantalla que despierta */
static char s_aviso[48], s_txt[2][64], s_noticia[160];
static uint32_t s_col[2];
static int s_arco_ini, s_arco_ancho;
static uint32_t s_arco_col;
static esp_lcd_touch_handle_t s_tactil;
static int s_suave;
static uint32_t s_mareo;                /* cuanto llevaba mareada la ultima vez que la agitaron */
static uint32_t s_oido_t, s_avisa_sonido;
static i2c_master_dev_handle_t s_pmu;

static uint32_t ahora(void) { return esp_timer_get_time() / 1000; }
static int pmu_leer(uint8_t r) { uint8_t v; return s_pmu && i2c_master_transmit_receive(s_pmu, &r, 1, &v, 1, 50) == ESP_OK ? v : -1; }
int lolo_bateria(void)            /* porcentaje, o -1 si no hay bateria */
{
    int e = pmu_leer(0x00);
    return e >= 0 && (e & 8) ? pmu_leer(0xA4) : -1;
}
bool lolo_cargando(void) { int e = pmu_leer(0x01); return e >= 0 && (e >> 5 & 3) == 1; }
static bool pmu_escribir(uint8_t r, uint8_t v) { return s_pmu && i2c_master_transmit(s_pmu, (uint8_t[]){ r, v }, 2, 50) == ESP_OK; }
/* El boton de hablar es tambien el de encendido: el AXP2101 apaga la placa si se mantiene presionado (REG22 bit 1).
 * Mientras alguien habla se desactiva; al soltar vuelve, como salida de emergencia si el programa se traba. */
static void boton_apaga(bool si)
{
    for (int i = 0; i < 3; i++) {
        int v = pmu_leer(0x22);
        if (v >= 0 && pmu_escribir(0x22, si ? v | 2 : v & ~2) && (pmu_leer(0x22) & 2) == (si ? 2 : 0)) return;
    }
    ESP_LOGW(TAG, "no pude cambiar el apagado del boton");
}
static void energia_iniciar(void)
{
    int causa = pmu_leer(0x21), en = pmu_leer(0x22), nivel = pmu_leer(0x27), comun = pmu_leer(0x10);
    ESP_LOGI(TAG, "energia: ultimo apagado %02x, REG22 %02x, REG27 %02x, REG10 %02x, reinicio %d", causa, en, nivel, comun, esp_reset_reason());
    if (nivel >= 0) pmu_escribir(0x27, nivel | 0x0C);                    /* 10 s en vez de 4 */
    if (comun >= 0 && (comun & 4)) pmu_escribir(0x10, comun & ~7);       /* sin el segundo apagado, a los 16 s */
    boton_apaga(true);
    ESP_LOGI(TAG, "energia: carga REG00 %02x, REG01 %02x, REG61 %02x, REG62 %02x, REG64 %02x, bateria %d mV", pmu_leer(0x00), pmu_leer(0x01), pmu_leer(0x61), pmu_leer(0x62), pmu_leer(0x64), (pmu_leer(0x34) & 0x3F) << 8 | pmu_leer(0x35));
    ESP_LOGI(TAG, "energia: queda REG22 %02x, REG27 %02x, REG10 %02x", pmu_leer(0x22), pmu_leer(0x27), pmu_leer(0x10));
}
void lolo_apagar(void)
{
    pantalla_limpiar();
    pantalla_texto(LADO / 2, "Hasta pronto", fuente_texto(), 0xFFFFFF);
    vTaskDelay(pdMS_TO_TICKS(900));
    int v = pmu_leer(0x10);
    if (v >= 0) pmu_escribir(0x10, (v & ~3) | 1);
}
static void renglon(int i, const char *s, const fuente_t *f, uint32_t c)
{
    if (!strcmp(s_txt[i], s) && s_col[i] == c) return;
    strlcpy(s_txt[i], s, sizeof s_txt[i]); s_col[i] = c;
    pantalla_texto(i ? Y_ABAJO : Y_ARRIBA, s, f, c);
}
static void arco(int ini, int ancho, uint32_t c)
{
    if (ini == s_arco_ini && ancho == s_arco_ancho && c == s_arco_col) return;
    if (!ancho && !s_arco_ancho) return;
    s_arco_ini = ini; s_arco_ancho = ancho; s_arco_col = c;
    pantalla_arco(ini, ancho, c);
}
/* Reparte la energia segun lo que pasa: radio, procesador, brillo y ritmo.
 * El sueno ligero solo con bateria y pantalla apagada: por USB cortaria el cable de datos. Antes de dormir se suelta
 * el USB, y al volver se conecta de nuevo: si no, el computador lo ve ir y venir diez veces por segundo y lo descarta. */
static void ahorrar(bool ya)
{
    static uint32_t tu; static int antes = -1; static bool usb0;
    uint32_t t = ahora();
    if (!tu || t - tu > (s_ahorro == 2 ? 90 : 1000)) { tu = t; int e = pmu_leer(0x00); if (e >= 0) s_usb = e >> 5 & 1; }
#ifdef PRUEBA_AHORRO
    s_usb = t > 95000;
#endif
    s_ahorro = s_apagada ? 2 : s_modo == M_DUERME || (!s_usb && (s_modo == M_REPOSO || (s_modo == M_MASCOTA && !mascota_ocupada())) && t - s_uso > QUIETA_A_LOS && t >= s_aviso_hasta) ? 1 : 0;
    if (s_ahorro == antes && s_usb == usb0 && !ya) return;
    int b = s_ahorro == 2 ? 0 : s_ahorro == 0 ? AJ.brillo : s_modo == M_DUERME ? 30 : 40;
    pantalla_brillo(b > AJ.brillo ? AJ.brillo : b);
    if (s_ahorro == antes && s_usb == usb0) return;
    if (antes >= 0 && !s_ahorro != !antes) esp_wifi_set_ps(s_ahorro ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    bool hondo = s_ahorro == 2 && !s_usb;
    static bool dormia;
    if (hondo && !dormia) { usb_serial_jtag_ll_phy_enable_pad(false); vTaskDelay(pdMS_TO_TICKS(20)); }
    esp_err_t e = esp_pm_configure(&(esp_pm_config_t){ .max_freq_mhz = 240, .min_freq_mhz = hondo ? 40 : 80, .light_sleep_enable = hondo });
    ESP_LOGI(TAG, "ahorro %d, %s%s", s_ahorro, s_usb ? "enchufada" : "con bateria", e == ESP_OK ? "" : ", sin control de energia");
    if (dormia && !hondo) usb_serial_jtag_ll_phy_enable_pad(true);
    dormia = hondo;
    antes = s_ahorro; usb0 = s_usb;
}
static void poner(modo_t m)
{
    modo_t era = s_modo;
    if (AJ.juguete && (m == M_REPOSO || m == M_FELIZ || m == M_RED || m == M_MAREO || m == M_NOTA)) m = M_MASCOTA;      /* ahi no hay nada mas */
    if (era == M_MASCOTA && m != era) mascota_callar();
    if ((era == M_MASCOTA) != (m == M_MASCOTA) || (era == M_CLAVE) != (m == M_CLAVE) || (s_modo == M_RED) != (m == M_RED) || (s_modo == M_AJUSTES) != (m == M_AJUSTES) || (s_modo == M_ENLACE) != (m == M_ENLACE)) { pantalla_limpiar(); s_txt[0][0] = s_txt[1][0] = 0; s_arco_ancho = 0; }
    if (m != s_modo) ESP_LOGI(TAG, "modo %d -> %d", s_modo, m);
    if (s_modo == M_ENLACE && m != M_ENLACE) red_pagina_cerrar();
    s_modo = m; s_desde = ahora(); s_mareo = 0;
    if (m == M_MASCOTA && era != m) { pantalla_adornos(NULL, 0); mascota_abrir(s_desde); }
    else if (era == M_MASCOTA && m != era) pantalla_adornos(NULL, 0);
    ahorrar(true);
}
static void avisar(const char *s) { strlcpy(s_aviso, s, sizeof s_aviso); s_aviso_hasta = ahora() + 2500; }
static void fin_voz(void) { char e[48]; if (voz_error(e, sizeof e)) avisar(e); poner(M_REPOSO); }
/* Como juguete no suena tan fuerte, y los avisos llegan callados y esperan a que salga. */
static void sonido(void) { voz_callada(s_abajo || AJ.juguete); voz_volumen(AJ.vol); }
static void ser_mascota(bool si)
{
    voz_cancelar();
    ajustes_poner(AJ_JUGUETE, si); sonido();
    if (!si) mascota_guardar();
    poner(M_REPOSO);
}
static void pedir_pin(pide_t para) { s_clave = para; candado_abrir(ahora(), para != PIDE_NADA); poner(M_CLAVE); }
static bool despertar(void)
{
    bool dormia = s_modo == M_DUERME;
    s_uso = ahora(); s_por_mover = false;
    if (s_apagada) {
        s_apagada = false; ahorrar(false);
        pantalla_despertar(); s_prende = ahora() + 60;
        voz_dormir(false);
        pantalla_limpiar(); s_txt[0][0] = s_txt[1][0] = 0; }
    if (dormia) poner(M_REPOSO);
    return dormia;
}
/* El servidor borra un aviso cuando la placa lo recibe: los que nadie ha visto se conservan aunque se apague. */
static void notas_guardar(void)
{
    nvs_handle_t h;
    if (nvs_open("notas", NVS_READWRITE, &h) != ESP_OK) return;
    esp_err_t e = s_nnotas ? nvs_set_blob(h, "v1", s_notas, s_nnotas * sizeof s_notas[0]) : nvs_erase_key(h, "v1");
    if (e == ESP_OK) nvs_commit(h);
    nvs_close(h);
}
static void notas_cargar(void)
{
    nvs_handle_t h; size_t n = sizeof s_notas;
    if (nvs_open("notas", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "v1", s_notas, &n) == ESP_OK) s_nnotas = n / sizeof s_notas[0];
    nvs_close(h);
    for (int i = 0; i < 4; i++) s_notas[i][sizeof s_notas[0] - 1] = 0;
}
static void guardar_nota(const char *s)
{
    if (s_nnotas == 4) { memmove(s_notas[0], s_notas[1], sizeof s_notas[0] * 3); s_nnotas = 3; }      /* se pierde la mas vieja */
    strlcpy(s_notas[s_nnotas++], s, sizeof s_notas[0]);
    notas_guardar();
}
static void siguiente_nota(void)
{
    if (++s_nota < s_nnotas) poner(M_NOTA);
    else { s_nnotas = s_nota = 0; notas_guardar(); poner(M_REPOSO); }
}
/* Levantarla o agitarla la despierta; agitarla la marea; boca abajo se calla y se apaga. */
static void moverse(uint32_t t)
{
    mov_rato(t);
    bool lev = mov_levantada(), agi = mov_agitada(), abajo = mov_boca_abajo();
    bool libre = s_modo == M_REPOSO || s_modo == M_FELIZ || s_modo == M_DUERME || s_modo == M_MAREO || s_modo == M_NOTA || s_modo == M_MASCOTA;
    if (lev || agi || abajo != s_abajo) ESP_LOGI(TAG, "movimiento:%s%s%s", lev ? " levantada" : "", agi ? " agitada" : "", abajo != s_abajo ? abajo ? " boca abajo" : " boca arriba" : "");
    if (abajo != s_abajo) {
        s_abajo = abajo; sonido();
        if (abajo && (s_modo == M_HABLA || s_modo == M_PIENSA || (s_modo == M_ESCUCHA && AJ.boton))) {
            if (s_noticia[0]) guardar_nota(s_noticia);
            s_noticia[0] = 0; voz_cancelar(); poner(M_DUERME);
        } else if (abajo && libre) poner(M_DUERME);
        if (!abajo) { if (s_modo != M_DUERME) avisar("Sonido activado"); else s_avisa_sonido = t | 1; }
    }
    if (s_abajo) {                           /* si le hablaron asi, contesta y vuelve a callarse */
        if (libre && s_modo != M_DUERME && t - s_uso > 1500) poner(M_DUERME);
        return;
    }
    if (s_modo == M_DUERME && (lev || agi)) {
        despertar(); mov_centrar(); s_por_mover = true;
        if (agi && AJ.juguete) mascota_agitada();
        else if (agi) poner(M_MAREO);
        else if (s_avisa_sonido && !s_nnotas && t - s_avisa_sonido < 5000) avisar("Sonido activado");
        s_avisa_sonido = 0;
    } else if (agi && (s_modo == M_REPOSO || s_modo == M_FELIZ)) { s_uso = t; poner(M_MAREO); }
    else if (agi && s_modo == M_MASCOTA) { s_uso = t; mascota_agitada(); }
    if (s_modo == M_REPOSO && s_nnotas) { s_nota = 0; poner(M_NOTA); }      /* lo que llego mientras estaba boca abajo */
}
static void botones(uint32_t t)
{
    static uint32_t h0, d0; static bool h, d, doble;
    bool nh = gpio_get_level(B_HABLAR), nd = !gpio_get_level(B_DORMIR);
#ifdef PRUEBA_FRASE
    nh = t % 24000 > 14000 && t % 24000 < 17200;      /* simula el boton */
#endif
#ifdef PRUEBA_TOQUES                         /* boton simulado, sin guardar el ajuste: inicio, fin, cual */
    static const int T[][3] = { { 15000, 15150, 0 }, { 40000, 40150, 0 }, { 60000, 60150, 0 }, { 61500, 61650, 0 } };
    AJ.boton = 1; nh = nd = false;
    for (int i = 0; i < 4; i++) if ((int)t >= T[i][0] && (int)t < T[i][1]) { if (T[i][2]) nd = true; else nh = true; }
#endif
    if (nh != h && t - h0 > 30) {
        uint32_t duro = t - h0; h = nh; h0 = t;
        boton_apaga(!h);
        /* AJ.boton 0: se mantiene y al soltar envia. 1: un toque empieza y otro envia; soltar no hace nada. */
        if (AJ.juguete) { if (!h) mascota_hablar(false); else if (!despertar() && s_modo == M_MASCOTA) mascota_hablar(true); }      /* nunca llega a voz_escuchar() */
        else if (h && s_modo == M_CLAVE) {}
        else if (h && AJ.boton && s_modo == M_ESCUCHA) { if (t - s_desde > 300) { voz_soltar(); poner(M_PIENSA); } }
        else if (h) { despertar(); if (s_modo != M_RED) { if (voz_escuchar()) poner(M_ESCUCHA); else { avisar(red_estado() == RED_LISTA ? "Conectando" : "Sin Wi-Fi"); poner(M_REPOSO); } } }
        else if (s_modo == M_ESCUCHA && !AJ.boton) { if (duro < 300) { voz_cancelar(); avisar("Mantén presionado"); poner(M_REPOSO); } else { voz_soltar(); poner(M_PIENSA); } }
    }
    if (nd != d && t - d0 > 30) {
        uint32_t duro = t - d0; d = nd; d0 = t;
        if (!d && doble) {}
        else if (!d && duro < 1500 && s_modo == M_CLAVE) poner(M_REPOSO);
        else if (!d && duro < 1500 && AJ.juguete) { if (!despertar() && !mascota_atras()) poner(M_DUERME); }
        else if (!d && duro < 1500 && s_modo == M_AJUSTES) poner(M_REPOSO);
        else if (!d && duro < 1500 && s_modo == M_RED) red_salir();
        else if (!d && duro < 1500 && s_modo == M_ENLACE) poner(M_REPOSO);
        else if (!d && duro < 1500 && !despertar() && s_modo != M_RED) { bool hablaba = s_modo == M_HABLA || s_modo == M_PIENSA || s_modo == M_ESCUCHA; voz_cancelar(); poner(hablaba ? M_REPOSO : M_DUERME); }
    }
    if (h && d && AJ.juguete) {                            /* los dos a la vez: salida del modo mascota */
        doble = true;
        if (s_modo != M_CLAVE && t - h0 > 1500 && t - d0 > 1500) { despertar(); if (candado_hay()) pedir_pin(PIDE_NADA); else ser_mascota(false); }
    } else if (!d) doble = false;
    if (d && !doble && t - d0 > 2000) { mascota_guardar(); lolo_apagar(); }
    if (h || d) { s_uso = t; s_por_mover = false; }
}
/* Lee el dedo. El controlador responde "invalido" cuando nadie toca; se espera a la segunda vez para darlo por suelto. */
static bool dedo(uint32_t t, int *x, int *y)
{
    static int ux, uy, faltas = 9;
    esp_lcd_touch_point_data_t p[1]; uint8_t n = 0;
    if (s_tactil && esp_lcd_touch_read_data(s_tactil) == ESP_OK) esp_lcd_touch_get_data(s_tactil, p, &n, 1);
#ifdef PRUEBA_DEDO                           /* dedo simulado: inicio, fin, x0, y0, x1, y1 */
    static const int G[][6] = { { 0, 300, 350, 233, 150, 233 }, { 1500, 1600, 391, 218, 391, 218 }, { 2500, 2600, 75, 218, 75, 218 }, { 3500, 4100, 233, 300, 233, 262 }, { 5000, 5600, 233, 262, 233, 300 },
        { 7000, 7250, 350, 250, 150, 250 }, { 8500, 8750, 350, 250, 150, 250 }, { 10000, 10100, 233, 210, 233, 210 }, { 16000, 16100, 90, 210, 90, 210 }, { 22000, 22100, 233, 412, 233, 412 } };
    n = 0;
    for (int i = 0; i < 10; i++) { int q = (int)t - 12000 - G[i][0], d = G[i][1] - G[i][0]; if (q >= 0 && q <= d) { n = 1; p[0].x = G[i][2] + (G[i][4] - G[i][2]) * q / d; p[0].y = G[i][3] + (G[i][5] - G[i][3]) * q / d; } }
#endif
    if (n) { ux = p[0].x; uy = p[0].y; faltas = 0; } else if (faltas < 9) faltas++;
    *x = ux; *y = uy;
    return faltas < 2;
}
static void tacto(uint32_t t)
{
    static bool toca, comido; static int x0, y0, v0, eje; static uint32_t t0;
    int x, y; bool n = dedo(t, &x, &y);
    if (s_modo == M_AJUSTES || s_modo == M_MASCOTA || s_modo == M_CLAVE) {
        static bool suelta;                  /* el gesto que abrio el panel no cuenta dentro de el */
        if (toca) suelta = true;
        toca = false;
        if (suelta && n) n = false; else suelta = false;
        if (s_modo == M_MASCOTA) {
            if (n || mascota_ocupada()) s_uso = t;
            if (n) s_por_mover = false;
            uint32_t limite = s_por_mover ? MIRON_DUERME : ajustes_dormir_ms();
            if (mascota_rato(t, n, x, y) || (limite && (int32_t)(t - s_uso) > (int32_t)limite)) poner(M_DUERME);
            return;
        }
        s_uso = t;
        if (s_modo == M_CLAVE) {
            int r = candado_rato(t, n, x, y);
            if (r) suelta = n;
            if (r > 0 && s_clave == PIDE_PIN) { poner(M_REPOSO); avisar("PIN guardado"); }
            else if (r > 0) ser_mascota(s_clave == PIDE_MASCOTA);
            else if (r < 0) poner(M_REPOSO);
            return;
        }
        if (!panel_rato(t, n, x, y)) poner(M_REPOSO);
        pide_t q = s_modo == M_AJUSTES ? panel_pide() : PIDE_NADA;
        if (q == PIDE_MASCOTA && candado_hay()) { suelta = true; ser_mascota(true); }
        else if (q != PIDE_NADA) pedir_pin(q);
        if (s_modo == M_AJUSTES && red_pagina()) { poner(M_ENLACE); toca = true; eje = 1; comido = true; }      /* el dedo sigue puesto */
        return;
    }
    static bool roce;                        /* toco con la pantalla apagada: aun no cuenta */
    if (n && !toca) { toca = true; eje = 0; x0 = x; y0 = y; v0 = AJ.vol; t0 = t; roce = s_apagada; comido = roce || despertar(); }
    else if (n && roce) {
        if (!s_apagada) roce = false;
        else if (abs(x - x0) > 40 || abs(y - y0) > 40 || !mov_calmada() || s_abajo) t0 = t + 100000;
        else if ((int32_t)(t - t0) >= DEDO_DESPIERTA) { roce = false; despertar(); }
    }
    else if (n) {
        s_uso = t; s_por_mover = false;
        int dx = x - x0, dy = y0 - y;
        if (!eje && (abs(dx) > 24 || abs(dy) > 24)) eje = abs(dx) > abs(dy) ? 1 : 2;
        if (comido || s_modo == M_RED) return;
        if (eje == 2) { ajustes_poner(AJ_VOLUMEN, v0 + dy / 3); s_vol_hasta = t + 1200; }
        else if (eje == 1 && abs(dx) > 60 && (s_modo == M_REPOSO || s_modo == M_FELIZ)) { poner(M_AJUSTES); panel_abrir(t); }
    } else if (toca) {
        toca = roce = false;
        if (!eje && !comido && t - t0 < 700 && s_modo == M_REPOSO) poner(M_FELIZ);
        else if (!eje && !comido && t - t0 < 700 && s_modo == M_NOTA) siguiente_nota();
        else if (!eje && !comido && t - t0 < 700 && s_modo == M_ENLACE && y0 > 380 && red_pagina() == 1) red_agregar();
    }
}
/* Codigo para agregar el celular sin cambiarse de red. */
static void pintar_enlace(uint32_t t)
{
    static int antes; static uint32_t desde;
    int p = red_pagina();
    s_uso = t;
    if (desde != s_desde || p != antes) {
        if (p == 2) { pantalla_limpiar(); pantalla_texto(LADO / 2 - 24, "Celular guardado", fuente_texto(), 0xFFFFFF); pantalla_texto(LADO / 2 + 24, "Ya puedes salir conmigo", fuente_texto(), 0xB9AEC8); }
        else { pantalla_qr(red_pagina_url()); pantalla_texto(74, "Escanéame", fuente_texto(), 0xFFFFFF); pantalla_texto(376, "Desde este mismo Wi-Fi", fuente_texto(), 0xB9AEC8); pantalla_texto(412, "¿No abre? Toca aquí", fuente_texto(), 0xFF8FB8); }
        desde = s_desde; antes = p; s_vol_hasta = t + (p == 2 ? 4000 : 600000);
    }
    if (t > s_vol_hasta) { s_vol_hasta = 0; poner(M_REPOSO); }
}
static void pintar_red(uint32_t t)
{
    static bool puesto; static red_estado_t antes;
    if (t - s_desde < 60) puesto = false;
    red_estado_t e = red_estado();
    if (!puesto || e != antes) {
        puesto = true; antes = e; pantalla_limpiar(); s_txt[0][0] = s_txt[1][0] = 0;
        if (e == RED_PORTAL) {
            char b[40];
            pantalla_qr(red_ap_qr());
            pantalla_texto(74, red_hubo_error() ? "No conectó. Intenta otra vez" : "Escanéame", fuente_texto(), 0xFFFFFF);
            snprintf(b, sizeof b, "Clave %s", red_ap_clave());
            pantalla_texto(376, red_ap_nombre(), fuente_texto(), 0xFF8FB8);
            pantalla_texto(412, b, fuente_texto(), 0xB9AEC8);
        } else if (e == RED_GUARDADA) {
            pantalla_texto(LADO / 2 - 24, "Red guardada", fuente_texto(), 0xFFFFFF);
            pantalla_texto(LADO / 2 + 24, "Ahora enciéndela", fuente_texto(), 0xB9AEC8);
        } else pantalla_texto(LADO / 2, e == RED_LISTA ? "¡Conectado!" : "Conectando", fuente_texto(), 0xFFFFFF);
    }
    if (e == RED_LISTA && t - s_desde > 1800) poner(M_FELIZ);
}
static void pintar(uint32_t t)
{
    static const anim_t A[] = { A_REPOSO, A_ESCUCHA, A_PIENSA, A_HABLA, A_FELIZ, A_DUERME };
    uint32_t en = t - s_desde;
    char arriba[32] = "", abajo[64] = "";
    uint32_t c0 = 0xFFFFFF, c1 = 0x9C92B0;
    const fuente_t *f = fuente_texto();
    time_t s = time(NULL); struct tm h; localtime_r(&s, &h);
    if (s_modo == M_REPOSO || s_modo == M_FELIZ || s_modo == M_DUERME) {
        if (h.tm_year > 120) { snprintf(arriba, sizeof arriba, "%d:%02d", h.tm_hour, h.tm_min); f = fuente_hora(); }
        if (s_modo == M_DUERME) c0 = 0x7C86C8;
    }
    if (s_modo == M_REPOSO) {
        static int b = -1; static uint32_t tb;
        if (!tb || t - tb > 30000) { tb = t; b = lolo_bateria(); }
        if (t < s_aviso_hasta) { strlcpy(abajo, s_aviso, sizeof abajo); c1 = 0xFFFFFF; }
        else if (red_estado() != RED_LISTA) strlcpy(abajo, "Buscando el Wi-Fi", sizeof abajo);
        else if (b >= 0 && b <= 15 && s_usb) snprintf(abajo, sizeof abajo, "Cargando %d%%", b);
        else if (b >= 0 && b <= 15) { snprintf(abajo, sizeof abajo, "Batería %d%%", b); c1 = 0xFF6A6A; }
        else strlcpy(abajo, !voz_conectada() ? "Conectando" : t / 6000 % 3 == 2 ? "Desliza para ajustes" : AJ.boton ? "Presiona para hablar" : "Mantén para hablar", sizeof abajo);
        uint32_t limite = s_por_mover ? MIRON_DUERME : ajustes_dormir_ms();
        if (limite && t - s_uso > limite) { poner(M_DUERME); return; }
    } else if (s_modo == M_ESCUCHA) { strlcpy(arriba, "Te escucho", sizeof arriba); c0 = 0x6FD3FF; if (AJ.boton && voz_estado() == VOZ_ESCUCHA) {
            bool dijo = voz_dijo_algo(); int falta = (dijo ? CALLADA_ENVIA : CALLADA_CIERRA) - (int)voz_silencio();
            if (falta <= 0) {
                ESP_LOGI(TAG, "silencio: %s", dijo ? "envia" : "cierra");
                if (dijo) { voz_soltar(); poner(M_PIENSA); } else { voz_cancelar(); avisar("No te oí"); poner(M_REPOSO); s_por_mover = true; }      /* y vuelve a dormirse pronto */
                return;
            }
            if (falta > 3000) strcpy(abajo, "Presiona para enviar");
            else { snprintf(abajo, sizeof abajo, dijo ? "Se envía en %d" : "No te oigo, cierro en %d", (falta + 999) / 1000); c1 = 0xFFFFFF; }
        } if (voz_estado() != VOZ_ESCUCHA && en > 100) { fin_voz(); return; } if (en > 85000) { voz_soltar(); poner(M_PIENSA); return; } }
    else if (s_modo == M_PIENSA) { strlcpy(arriba, "Pensando", sizeof arriba); c0 = 0xFFE05C; if (voz_estado() == VOZ_HABLA) { poner(M_HABLA); return; } if (voz_estado() == VOZ_NADA) { fin_voz(); return; } }
    else if (s_modo == M_HABLA && voz_estado() != VOZ_HABLA && !(s_noticia[0] && voz_estado() == VOZ_PIENSA)) { s_noticia[0] = 0; fin_voz(); return; }
    else if (s_modo == M_MAREO) { if (mov_sacudiendo() && en < 6000) s_mareo = en; if (en - s_mareo > 2600) { poner(M_REPOSO); return; } }
    else if (s_modo == M_NOTA) {
        int n = strlen(s_notas[s_nota]);
        if (s_nnotas > 1) snprintf(arriba, sizeof arriba, "Aviso %d de %d", s_nota + 1, s_nnotas); else strcpy(arriba, "Aviso");
        c0 = 0xFFE05C;
        if (en > (n < 28 ? 5000 : 3500 + n * 145)) { siguiente_nota(); return; }
    }
    if (s_modo != M_HABLA) s_noticia[0] = 0;
    if (s_modo == M_ESCUCHA || s_modo == M_PIENSA || s_modo == M_HABLA || s_modo == M_NOTA || s_modo == M_MAREO) s_uso = t;
    else if (s_modo == M_FELIZ && en > 2400) { poner(M_REPOSO); return; }

    int ini = 0, ancho = 0; uint32_t ca = 0;
    if (t < s_vol_hasta) {
        ini = 225; ancho = 270 * AJ.vol / 100; ca = 0xFFFFFF; f = fuente_texto(); c0 = 0xFFFFFF;
        snprintf(arriba, sizeof arriba, AJ.vol ? "Volumen %d" : "Silencio", AJ.vol);
    } else if (s_modo == M_ESCUCHA) { s_suave += (voz_nivel() - s_suave) / 3; ancho = 24 + s_suave * 3 / 2; ini = 180 - ancho / 2; ca = 0x6FD3FF; }
    else if (s_modo == M_PIENSA) { ini = en / 4 % 360; ancho = 75; ca = 0xFFE05C; }
    else if (s_modo == M_HABLA) { s_suave += (voz_nivel() - s_suave) / 3; ancho = 24 + s_suave * 3 / 2; ini = -ancho / 2; ca = 0xFF5F8F; }
    float mx = 0, my = 0, cuanto = 0;
    if (s_modo == M_REPOSO) { mov_mirar(&mx, &my); cuanto = sqrtf(mx * mx + my * my); }
    if (s_mirando ? cuanto < .10f : cuanto > .22f) { s_mirando = !s_mirando; if (!s_mirando && s_modo == M_REPOSO) s_desde = t; }      /* retoma el reposo desde el centro */
    if (s_mirando) pantalla_mirada(mx, my);
    else pantalla_cuadro(s_modo == M_MAREO ? A_MAREO : s_modo == M_NOTA ? A_FELIZ : A[s_modo], t - s_desde);
    renglon(0, arriba, f, c0);
    char oi[256] = "";
    if (s_modo == M_PIENSA) voz_oido(oi, sizeof oi);
    else if (s_modo == M_HABLA) strlcpy(oi, s_noticia, sizeof oi);
    else if (s_modo == M_NOTA) { strlcpy(oi, s_notas[s_nota], sizeof oi); s_oido_t = s_desde; }
    if (oi[0]) { if (!s_txt[1][0]) s_oido_t = t; pantalla_texto_largo(Y_ABAJO, oi, fuente_texto(), 0xFFE9A0, t - s_oido_t); s_txt[1][0] = 1; s_txt[1][1] = 0; }
    else renglon(1, abajo, fuente_texto(), c1);
    arco(ini, ancho, ca);
}
static void vida(void *a)
{
    uint32_t cuenta = 0, t0 = ahora(), trabajo = 0;
    TickType_t paso = xTaskGetTickCount();
    s_uso = t0; s_modo = M_REPOSO;
    poner(red_estado() == RED_PORTAL ? M_RED : M_REPOSO);
#ifdef PRUEBA_PANEL
    vTaskDelay(pdMS_TO_TICKS(9000)); pantalla_limpiar(); pantalla_cuadro(A_REPOSO, 0);
    const fuente_t *ft = fuente_texto();
    pantalla_texto(Y_ARRIBA, "10:45", fuente_hora(), 0xFFFFFF); pantalla_texto(Y_ABAJO, "Mantén para hablar", ft, 0x9C92B0); pantalla_arco(0, 0, 0); lienzo_volcar("1 reposo");
    pantalla_texto(Y_ARRIBA, "Te escucho", ft, 0x6FD3FF); pantalla_arco(90, 180, 0x6FD3FF); lienzo_volcar("2 escucha");
    pantalla_texto(Y_ARRIBA, "Pensando", ft, 0xFFE05C); pantalla_texto_largo(Y_ABAJO, "Lolo, a ver", ft, 0xFFE9A0, 0); pantalla_arco(300, 200, 0xFFE05C); lienzo_volcar("3 piensa corto");
    pantalla_texto_largo(Y_ABAJO, "Lolo, ¿a cuánto está el dólar hoy en Colombia?", ft, 0xFFE9A0, 0); lienzo_volcar("4 largo inicio");
    pantalla_texto_largo(Y_ABAJO, "Lolo, ¿a cuánto está el dólar hoy en Colombia?", ft, 0xFFE9A0, 2500); lienzo_volcar("5 largo mitad");
    pantalla_texto(Y_ARRIBA, "", ft, 0); pantalla_texto(Y_ABAJO, "", ft, 0); lienzo_volcar("6 habla");
    pantalla_texto(Y_ARRIBA, "Volumen 86", ft, 0xFFFFFF); pantalla_arco(225, 232, 0xFFFFFF); lienzo_volcar("7 volumen");
    pantalla_texto(Y_ARRIBA, "1:11", fuente_hora(), 0xFFFFFF); pantalla_texto(Y_ABAJO, "Desliza para ajustes", ft, 0x9C92B0); pantalla_arco(0, 0, 0); lienzo_volcar("8 reposo");
    pantalla_texto(Y_ARRIBA, "Te escucho", ft, 0x6FD3FF); pantalla_texto(Y_ABAJO, "Presiona para enviar", ft, 0x9C92B0); pantalla_arco(93, 174, 0x6FD3FF); lienzo_volcar("9 toque"); panel_volcar(); pantalla_limpiar();
#endif
    for (;;) {
        uint32_t t = ahora(); int64_t u = esp_timer_get_time();
#ifdef PRUEBA_AHORRO                         /* nadie la interrumpe hasta que termine */
        if (t > 112000)
#endif
        { botones(t); tacto(ahora()); }        /* botones() puede demorar: la hora se lee de nuevo */
        moverse(ahora());
        mascota_tiempo(ahora(), s_modo == M_DUERME || !AJ.juguete);
#ifdef PRUEBA_PAGINA
        { static bool ya; if (!ya && t > 12000 && voz_conectada()) { ya = true; red_pagina_abrir(); poner(M_ENLACE); } }
#endif
#ifdef PRUEBA_AHORRO
        { static int cortes; static bool c0; static uint32_t tr; bool c = voz_conectada(); if (c0 && !c) cortes++; c0 = c;
          if (t > 112000 && t - tr > 10000) { tr = t; ESP_LOGW(TAG, "prueba: despierta, cortes %d, conectada %d", cortes, c); if (t < 180000) esp_pm_dump_locks(stdout); } }
        { static int f; if (f == 0 && t > 15000) { f = 1; s_uso = t; poner(M_DUERME); } else if (f == 1 && t > 90000) { f = 2; despertar(); } else if (f == 2 && t > 104000) { f = 3; esp_pm_dump_locks(stdout); if (voz_escuchar()) poner(M_ESCUCHA); } else if (f == 3 && t > 107000) { f = 4; ESP_LOGW(TAG, "prueba: nivel del microfono %d", voz_nivel()); voz_cancelar(); poner(M_REPOSO); voz_tono(); } }
#endif
        t = ahora();                         /* los botones pueden cambiar s_desde: nunca restar una hora anterior */
        if (s_modo != M_RED && voz_aviso(s_noticia, sizeof s_noticia)) {
            if (s_abajo || AJ.juguete) { guardar_nota(s_noticia); s_noticia[0] = 0; } else {
            despertar(); s_uso = t; poner(M_HABLA); s_oido_t = t; } }
        int oa, ov;
        if (voz_orden(&oa, &ov)) ajustes_poner(oa, ov);
        ajustes_rato(t);
        if (s_prende && t >= s_prende) { s_prende = 0; pantalla_mostrar(); ahorrar(true); }
        ahorrar(false);
        if (s_modo == M_AJUSTES || s_modo == M_MASCOTA || s_modo == M_CLAVE) {}           /* el panel se dibuja solo, en tacto() */
        else if (s_modo == M_RED) pintar_red(t);
        else if (s_modo == M_ENLACE) pintar_enlace(t);
        else if (s_modo == M_DUERME && (s_apagada || s_abajo || (s_por_mover && t - s_desde > 2000) || (s_usb ? t - s_uso > APAGA_A_LOS : t - s_desde > APAGA_BATERIA))) {
            if (!s_apagada) { s_apagada = true; s_prende = 0; s_por_mover = false; mov_olvidar(); pantalla_limpiar(); pantalla_brillo(0); pantalla_dormir(); voz_dormir(true); }
        }
        else pintar(t);
        trabajo += esp_timer_get_time() - u; cuenta++;
        if (t - t0 > 10000) {
            ESP_LOGI(TAG, "%.1f cuadros/s, %.1f ms de trabajo, RAM %u KB, PSRAM %u KB, bateria %d, red %d", cuenta * 1000.f / (t - t0), trabajo / 1000.f / cuenta,
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, lolo_bateria(), red_estado());
            t0 = t; cuenta = trabajo = 0;
        }
        if (!xTaskDelayUntil(&paso, pdMS_TO_TICKS(s_ahorro == 2 ? 100 : s_ahorro && !s_mirando ? 80 : 40))) { paso = xTaskGetTickCount(); vTaskDelay(1); }
    }
}
void app_main(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { ESP_ERROR_CHECK(nvs_flash_erase()); e = nvs_flash_init(); }
    ESP_ERROR_CHECK(e);
    ajustes_cargar();
    mascota_cargar();
    notas_cargar();
    ESP_ERROR_CHECK(bsp_i2c_init());
    const i2c_device_config_t pmu = { .device_address = 0x34, .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &pmu, &s_pmu) != ESP_OK) s_pmu = NULL;
    energia_iniciar();
    ESP_LOGI(TAG, "movimiento: %s", mov_iniciar(bsp_i2c_get_handle()) ? "listo" : "sin sensor");
    gpio_config(&(gpio_config_t){ .pin_bit_mask = 1ULL << B_HABLAR, .mode = GPIO_MODE_INPUT });
    gpio_config(&(gpio_config_t){ .pin_bit_mask = 1ULL << B_DORMIR, .mode = GPIO_MODE_INPUT, .pull_up_en = 1 });
    /* En el sueno ligero estas patas conservan su nivel: si quedan sueltas, el panel o el tactil se reinician. */
    static const uint8_t P[] = { 0, 1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 15, 38, 46 };
    ESP_ERROR_CHECK(pantalla_init());
    const bsp_display_cfg_t tc = { .touch_flags = { .mirror_x = 1, .mirror_y = 1 } };
    if (bsp_touch_new(&tc, &s_tactil) != ESP_OK) { ESP_LOGE(TAG, "sin tactil"); s_tactil = NULL; }
    voz_iniciar();
    sonido();
    for (int i = 0; i < sizeof P; i++) gpio_sleep_sel_dis(P[i]);
    red_iniciar();
    xTaskCreatePinnedToCore(vida, "vida", 8192, NULL, 5, NULL, 1);
}
