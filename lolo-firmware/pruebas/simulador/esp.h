/* Lo minimo de ESP-IDF para compilar la pantalla y la mascota en el computador. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef int esp_err_t;
enum { ESP_OK, ESP_FAIL, ESP_ERR_NO_MEM, ESP_ERR_NOT_FOUND, ESP_ERR_INVALID_VERSION, ESP_ERR_INVALID_STATE, ESP_ERR_NVS_NOT_FOUND };
#define ESP_LOGI(t, f, ...) (sim_habla ? (void)printf("  %s: " f "\n", t, ##__VA_ARGS__) : (void)0)
#define ESP_LOGW(t, f, ...) printf("  AVISO %s: " f "\n", t, ##__VA_ARGS__)
#define ESP_LOGE ESP_LOGW
#define ESP_RETURN_ON_FALSE(c, e, t, ...) do { if (!(c)) { ESP_LOGE(t, __VA_ARGS__); return e; } } while (0)
#define ESP_RETURN_ON_ERROR(x, t, ...) do { esp_err_t e_ = (x); if (e_) { ESP_LOGE(t, __VA_ARGS__); return e_; } } while (0)
#define ESP_LOG_WARN 0
#define esp_log_level_set(t, n) ((void)0)
extern bool sim_habla; extern uint32_t sim_ms; extern int64_t sim_hora;
time_t sim_time(time_t *t);
static inline const char *esp_err_to_name(esp_err_t e) { return e ? "error" : "ok"; }
static inline int64_t esp_timer_get_time(void) { return sim_ms * 1000LL; }
static inline uint32_t esp_random(void) { return (uint32_t)random() << 1; }
#define IRAM_ATTR
#define MALLOC_CAP_DMA 0
#define MALLOC_CAP_INTERNAL 0
#define MALLOC_CAP_SPIRAM 0
#define heap_caps_malloc(n, c) malloc(n)
#define heap_caps_calloc(n, m, c) calloc(n, m)
typedef int BaseType_t; typedef int SemaphoreHandle_t; typedef int gpio_num_t;
#define pdFALSE 0
#define pdTRUE 1
#define portMAX_DELAY 0
#define pdMS_TO_TICKS(x) (x)
#define xSemaphoreGiveFromISR(s, a) ((void)(a))
#define portYIELD_FROM_ISR(a) ((void)(a))
#define xSemaphoreTake(s, t) ((void)(s))
#define xSemaphoreGive(s) ((void)(s))
#define xSemaphoreCreateCounting(a, b) 1
#define xSemaphoreCreateBinary() 1
#define vTaskDelay(x) ((void)0)
/* panel */
typedef int esp_lcd_panel_handle_t, esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t;
typedef struct { bool (*on_color_trans_done)(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *); } esp_lcd_panel_io_callbacks_t;
typedef struct { int max_transfer_sz; } bsp_display_config_t;
esp_err_t esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t p, int x0, int y0, int x1, int y1, const void *d);
#define esp_lcd_panel_io_tx_param(a, b, c, d) ((void)(c))
#define esp_lcd_panel_io_register_event_callbacks(a, b, c) ((void)(b), ESP_OK)
#define bsp_display_new(c, p, i) ((void)(c), *(p) = *(i) = 1, ESP_OK)
typedef struct { uint64_t pin_bit_mask; int mode, intr_type; } gpio_config_t;
#define GPIO_NUM_13 13
#define GPIO_MODE_INPUT 0
#define GPIO_INTR_POSEDGE 0
#define gpio_config(c) ((void)(c))
#define gpio_install_isr_service(x) ESP_OK
#define gpio_isr_handler_add(a, b, c) ((void)(b))
/* particion, jpeg y qr */
typedef struct { size_t size; } esp_partition_t; typedef int esp_partition_mmap_handle_t;
#define ESP_PARTITION_TYPE_DATA 0
#define ESP_PARTITION_MMAP_DATA 0
const esp_partition_t *esp_partition_find_first(int t, int s, const char *n);
esp_err_t esp_partition_mmap(const esp_partition_t *p, size_t o, size_t n, int m, const void **d, esp_partition_mmap_handle_t *h);
typedef struct { uint8_t *inbuf; int inbuf_len; uint8_t *outbuf; } jpeg_dec_io_t;
typedef struct { int width, height; } jpeg_dec_header_info_t;
typedef struct { int output_type; } jpeg_dec_config_t; typedef int jpeg_dec_handle_t;
enum { JPEG_ERR_OK, JPEG_PIXEL_FORMAT_RGB565_BE };
#define DEFAULT_JPEG_DEC_CONFIG() { 0 }
#define jpeg_calloc_align(n, a) calloc(1, n)
#define jpeg_dec_open(c, h) ((void)(c), *(h) = 1, JPEG_ERR_OK)
int jpeg_dec_parse_header(jpeg_dec_handle_t h, jpeg_dec_io_t *io, jpeg_dec_header_info_t *i);
int jpeg_dec_process(jpeg_dec_handle_t h, jpeg_dec_io_t *io);
typedef const uint8_t *esp_qrcode_handle_t;
typedef struct { void (*display_func_with_cb)(esp_qrcode_handle_t, void *); int max_qrcode_version, qrcode_ecc_level; void *user_data; } esp_qrcode_config_t;
#define ESP_QRCODE_ECC_MED 0
#define esp_qrcode_get_size(q) 29
#define esp_qrcode_get_module(q, x, y) (((x) * 7 + (y) * 3) % 5 < 2)
#define esp_qrcode_generate(c, t) ((void)(t), (c)->display_func_with_cb(NULL, NULL))
/* memoria */
typedef int nvs_handle_t; enum { NVS_READONLY, NVS_READWRITE };
#define nvs_open(n, m, h) (*(h) = 1, ESP_OK)
#define nvs_close(h) ((void)(h))
#define nvs_commit(h) ESP_OK
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *d, size_t *n);
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *d, size_t n);
