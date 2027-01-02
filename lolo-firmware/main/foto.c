/* Disparador de camara: control remoto Bluetooth LE (HID) que le sube el volumen al iPhone.
 * Intervalos, emparejamiento y conexion segun Accessory Design Guidelines de Apple, capitulo 57. */
#include "foto.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "ajustes.h"

#define NOMBRE "Lolo"
#define CONTROL 0x03C0              /* apariencia: HID generico */
#define RAM_LIBRE (56 * 1024)       /* interna: lo que toma el Bluetooth mas un margen para Wi-Fi y TLS */
#define RAM_BLOQUE (16 * 1024)      /* el controlador pide unos 13 KB seguidos */
#define PRESION 80                  /* ms; si se mantiene, el iPhone graba video o toma una rafaga */
#define REINTENTO 30
#define NADIE BLE_HS_CONN_HANDLE_NONE

static const char *TAG = "foto";
void ble_store_config_init(void);   /* NimBLE no la declara en ningun .h */
static bool s_abierta;
static volatile bool s_lista, s_cierra, s_cifrada, s_suscrita;
static volatile uint16_t s_con = NADIE;
static volatile int s_paso;         /* 0 quieto, 1 por presionar, 2 por soltar */
static int s_faltan;
static uint16_t s_informe;
static uint8_t s_boton;
static struct ble_npl_callout s_tiro;

static const uint8_t MAPA[] = {
    0x05, 0x0C,         /* pagina: consumo */
    0x09, 0x01,         /* control de consumo */
    0xA1, 0x01,         /* coleccion: aplicacion */
    0x85, 0x01,         /*   informe 1 */
    0x15, 0x00,         /*   de 0 */
    0x25, 0x01,         /*   a 1 */
    0x75, 0x01,         /*   de un bit */
    0x95, 0x02,         /*   dos */
    0x09, 0xE9,         /*   subir volumen */
    0x09, 0xEA,         /*   bajar volumen */
    0x81, 0x02,         /*   entrada: dato, variable, absoluto */
    0x95, 0x06,         /*   seis de relleno */
    0x81, 0x03,         /*   entrada: constante */
    0xC0,
};
static const uint8_t INFO[] = { 0x11, 0x01, 0x00, 0x02 };                       /* HID 1.11, sin pais, se reconecta sola */
static const uint8_t REFERENCIA[] = { 0x01, 0x01 };                             /* informe 1, de entrada */
static const uint8_t PNP[] = { 0x01, 0xE5, 0x02, 0x01, 0x00, 0x00, 0x01 };      /* fabricante Bluetooth 0x02E5 (Espressif), producto 1, version 1.0 */
static const uint8_t MODO[] = { 1 };                                            /* solo modo informe */

typedef struct { const void *p; uint8_t n; } dato_t;
#define DATO(x) (void *)&(const dato_t){ x, sizeof x }

static int acceso(uint16_t con, uint16_t h, struct ble_gatt_access_ctxt *c, void *arg)
{
    const dato_t *d = arg;
    if (c->op == BLE_GATT_ACCESS_OP_WRITE_CHR) return 0;      /* suspender o cambiar de modo: aqui no cambia nada */
    return os_mbuf_append(c->om, d->p, d->n) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}
static int bateria(uint16_t con, uint16_t h, struct ble_gatt_access_ctxt *c, void *arg)
{
    int b = lolo_bateria();
    uint8_t v = b < 0 || b > 100 ? 100 : b;
    return os_mbuf_append(c->om, &v, 1) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

/* Lo del control exige cifrado: al negarle la lectura, el iPhone pide emparejarse. */
#define LEE (BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC)
#define ESCRIBE (BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC)
#define U(x) BLE_UUID16_DECLARE(x)
static const struct ble_gatt_svc_def SERVICIOS[] = {
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = U(0x180A), .characteristics = (struct ble_gatt_chr_def[]) {       /* el aparato */
        { .uuid = U(0x2A29), .access_cb = acceso, .arg = (void *)&(const dato_t){ NOMBRE, sizeof NOMBRE - 1 }, .flags = BLE_GATT_CHR_F_READ },
        { .uuid = U(0x2A50), .access_cb = acceso, .arg = DATO(PNP), .flags = BLE_GATT_CHR_F_READ },
        { 0 } } },
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = U(0x180F), .characteristics = (struct ble_gatt_chr_def[]) {       /* bateria */
        { .uuid = U(0x2A19), .access_cb = bateria, .flags = BLE_GATT_CHR_F_READ },
        { 0 } } },
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = U(0x1812), .characteristics = (struct ble_gatt_chr_def[]) {       /* control */
        { .uuid = U(0x2A4A), .access_cb = acceso, .arg = DATO(INFO), .flags = LEE },
        { .uuid = U(0x2A4B), .access_cb = acceso, .arg = DATO(MAPA), .flags = LEE },
        { .uuid = U(0x2A4C), .access_cb = acceso, .flags = ESCRIBE },
        { .uuid = U(0x2A4E), .access_cb = acceso, .arg = DATO(MODO), .flags = LEE | ESCRIBE },
        { .uuid = U(0x2A4D), .access_cb = acceso, .arg = (void *)&(const dato_t){ &s_boton, 1 }, .val_handle = &s_informe,
          .flags = LEE | BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC,
          .descriptors = (struct ble_gatt_dsc_def[]) {
            { .uuid = U(0x2908), .access_cb = acceso, .arg = DATO(REFERENCIA), .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC },
            { 0 } } },
        { 0 } } },
    { 0 }
};

static int evento(struct ble_gap_event *e, void *arg);
static void anunciar(bool rapido)            /* 20 ms durante 30 s y despues 152.5 ms */
{
    if (s_cierra || s_con != NADIE) return;
    struct ble_hs_adv_fields f = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .appearance = CONTROL, .appearance_is_present = 1,
        .uuids16 = &(const ble_uuid16_t)BLE_UUID16_INIT(0x1812), .num_uuids16 = 1, .uuids16_is_complete = 1,
        .name = (const uint8_t *)NOMBRE, .name_len = sizeof NOMBRE - 1, .name_is_complete = 1,
    };
    struct ble_gap_adv_params p = { .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN };
    p.itvl_min = p.itvl_max = rapido ? 32 : 244;
    int rc = ble_gap_adv_set_fields(&f);
    if (!rc) rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, rapido ? 30000 : BLE_HS_FOREVER, &p, evento, NULL);
    if (rc && rc != BLE_HS_EALREADY) ESP_LOGW(TAG, "no se pudo anunciar: %d", rc);
}
static bool listo(void) { return s_con != NADIE && s_cifrada && s_suscrita; }

/* Corre en la tarea de NimBLE, igual que tiro(). */
static int evento(struct ble_gap_event *e, void *arg)
{
    bool antes = listo();
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        s_cifrada = s_suscrita = false;
        if (e->connect.status == 0) s_con = e->connect.conn_handle;
        else anunciar(true);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "desconectado: %d", e->disconnect.reason);
        s_con = NADIE; s_cifrada = s_suscrita = false;
        anunciar(true);
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        anunciar(false);
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        s_cifrada = e->enc_change.status == 0;
        if (!s_cifrada) { ESP_LOGW(TAG, "sin cifrado: %d", e->enc_change.status); ble_gap_terminate(e->enc_change.conn_handle, BLE_ERR_REM_USER_CONN_TERM); }
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (e->subscribe.attr_handle == s_informe) s_suscrita = e->subscribe.cur_notify;
        break;
    }
    if (!antes && listo()) {                 /* de 30 a 45 ms, y 6 s para darlo por perdido: el Wi-Fi le quita turnos a la radio */
        ESP_LOGI(TAG, "listo para disparar");
        ble_gap_update_params(s_con, &(struct ble_gap_upd_params){ .itvl_min = 24, .itvl_max = 36, .supervision_timeout = 600 });
    }
    return 0;
}
static int mandar(uint8_t b)
{
    s_boton = b;
    struct os_mbuf *m = s_con == NADIE ? NULL : ble_hs_mbuf_from_flat(&b, 1);
    return m ? ble_gatts_notify_custom(s_con, s_informe, m) : BLE_HS_ENOMEM;
}
static void tiro(struct ble_npl_event *e)
{
    if (s_paso == 1 && mandar(1) == 0) {
        s_paso = 2; s_faltan = 10;
        ble_npl_callout_reset(&s_tiro, ble_npl_time_ms_to_ticks32(PRESION));
    } else if (s_paso == 2 && mandar(0) && s_con != NADIE) {      /* si no se suelta, el telefono sigue subiendo el volumen */
        if (s_faltan-- > 0) ble_npl_callout_reset(&s_tiro, ble_npl_time_ms_to_ticks32(REINTENTO));
        else { ble_gap_terminate(s_con, BLE_ERR_REM_USER_CONN_TERM); s_paso = 0; }
    } else s_paso = 0;
}
static void sincronizado(void) { s_lista = true; anunciar(true); }
static void reiniciado(int razon) { ESP_LOGW(TAG, "el Bluetooth se reinicio: %d", razon); s_con = NADIE; s_cifrada = s_suscrita = false; }
static void anfitrion(void *p) { nimble_port_run(); nimble_port_freertos_deinit(); }

bool foto_abrir(void)
{
    if (s_abierta && s_cierra) foto_cerrar();      /* la vez pasada no pudo cerrar */
    if (s_abierta) return !s_cierra;
    /* NimBLE se detiene con un assert si le falta memoria a mitad de camino: mejor mirar antes. */
    size_t libre = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), bloque = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (libre < RAM_LIBRE || bloque < RAM_BLOQUE) { ESP_LOGW(TAG, "falta memoria: %u libres, bloque de %u", (unsigned)libre, (unsigned)bloque); return false; }
    s_lista = s_cierra = s_cifrada = s_suscrita = false; s_con = NADIE; s_paso = s_boton = 0;
    if (nimble_port_init() != ESP_OK) return false;
    ble_hs_cfg.sync_cb = sincronizado;
    ble_hs_cfg.reset_cb = reiniciado;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;      /* si no caben mas telefonos, sale el mas viejo */
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1; ble_hs_cfg.sm_mitm = 0; ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init(); ble_svc_gatt_init();
    ble_store_config_init();
    int rc = ble_gatts_count_cfg(SERVICIOS);
    if (!rc) rc = ble_gatts_add_svcs(SERVICIOS);
    if (!rc) rc = ble_svc_gap_device_name_set(NOMBRE);
    if (!rc) rc = ble_svc_gap_device_appearance_set(CONTROL);
    if (!rc) rc = ble_npl_callout_init(&s_tiro, nimble_port_get_dflt_eventq(), tiro, NULL);
    if (rc || esp_nimble_enable(anfitrion) != ESP_OK) {
        ESP_LOGW(TAG, "no abrio: %d", rc);
        ble_npl_callout_deinit(&s_tiro);
        nimble_port_deinit();
        return false;
    }
    s_abierta = true;
    for (int i = 0; i < 100 && !s_lista; i++) vTaskDelay(pdMS_TO_TICKS(10));      /* cerrar antes de que arranque no seria seguro */
    if (!s_lista) { foto_cerrar(); return false; }
    ESP_LOGI(TAG, "abierto: uso %d de RAM interna", (int)(libre - heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
    return true;
}
void foto_cerrar(void)
{
    if (!s_abierta) return;
    for (int i = 0; i < 20 && s_paso; i++) vTaskDelay(pdMS_TO_TICKS(10));         /* que alcance a soltar el boton */
    s_cierra = true;
    int rc = nimble_port_stop();             /* espera la desconexion, hasta BT_NIMBLE_HS_STOP_TIMEOUT_MS */
    if (rc) { ESP_LOGE(TAG, "no cerro: %d", rc); return; }
    ble_npl_callout_stop(&s_tiro);           /* antes de liberar: si no, podria dispararse a medias */
    ble_npl_callout_deinit(&s_tiro);
    nimble_port_deinit();
    s_con = NADIE; s_cifrada = s_suscrita = false; s_paso = 0;
    s_abierta = false;
}
int foto_estado(void) { return !s_abierta ? 0 : listo() ? 2 : 1; }
bool foto_disparar(void)
{
    if (foto_estado() != 2 || s_paso) return false;
    s_paso = 1;
    if (ble_npl_callout_reset(&s_tiro, 1) == BLE_NPL_OK) return true;
    s_paso = 0;
    return false;
}
void foto_olvidar(void)
{
    bool estaba = s_abierta;
    foto_cerrar();
    nvs_handle_t h;
    if (nvs_open("nimble_bond", NVS_READWRITE, &h) == ESP_OK) { nvs_erase_all(h); nvs_commit(h); nvs_close(h); }
    if (estaba) foto_abrir();
}
