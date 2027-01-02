#include <math.h>
#include "esp.h"
#include <jpeglib.h>
#include "ajustes.h"
#include "diario.h"
#include "mascota.h"
#include "movimiento.h"
#include "pantalla.h"
#include "voz.h"

__asm__(".globl _binary_iconos_bin_start\n_binary_iconos_bin_start:\n.incbin \"" RAIZ "/assets/iconos.bin\"\n");

bool sim_habla; uint32_t sim_ms = 1000; int64_t sim_hora;
time_t sim_time(time_t *t) { return sim_hora ? sim_hora + sim_ms / 1000 : 0; }
static uint16_t s_panel[LADO * LADO];
esp_err_t esp_lcd_panel_draw_bitmap(int p, int x0, int y0, int x1, int y1, const void *d)
{
    if (x0 < 0 || y0 < 0 || x1 > LADO || y1 > LADO || (x0 | y0 | x1 | y1) & 1) { printf("FALLA: envio fuera de la pantalla o impar: %d %d %d %d\n", x0, y0, x1, y1); exit(1); }
    for (int y = y0; y < y1; y++) memcpy(s_panel + y * LADO + x0, (const uint16_t *)d + (y - y0) * (x1 - x0), (x1 - x0) * 2);
    return ESP_OK;
}
static esp_partition_t s_part; static uint8_t *s_anim;
const esp_partition_t *esp_partition_find_first(int t, int s, const char *n)
{
    FILE *f = fopen(RAIZ "/assets/anim.bin", "rb"); fseek(f, 0, SEEK_END); s_part.size = ftell(f); rewind(f);
    s_anim = malloc(s_part.size); fread(s_anim, 1, s_part.size, f); fclose(f);
    return &s_part;
}
esp_err_t esp_partition_mmap(const esp_partition_t *p, size_t o, size_t n, int m, const void **d, int *h) { *d = s_anim; return ESP_OK; }
static int jpeg(jpeg_dec_io_t *io, jpeg_dec_header_info_t *i)
{
    struct jpeg_decompress_struct c; struct jpeg_error_mgr e; c.err = jpeg_std_error(&e);
    jpeg_create_decompress(&c); jpeg_mem_src(&c, io->inbuf, io->inbuf_len); jpeg_read_header(&c, TRUE);
    if (i) { i->width = c.image_width; i->height = c.image_height; }
    else {
        jpeg_start_decompress(&c); uint8_t fila[LADO * 3], *q = fila; uint16_t *o = (uint16_t *)io->outbuf;
        while (c.output_scanline < c.output_height) { jpeg_read_scanlines(&c, &q, 1); for (unsigned x = 0; x < c.output_width; x++) *o++ = __builtin_bswap16((fila[x * 3] >> 3) << 11 | (fila[x * 3 + 1] >> 2) << 5 | fila[x * 3 + 2] >> 3); }
    }
    jpeg_destroy_decompress(&c);
    return JPEG_ERR_OK;
}
int jpeg_dec_parse_header(int h, jpeg_dec_io_t *io, jpeg_dec_header_info_t *i) { return jpeg(io, i); }
int jpeg_dec_process(int h, jpeg_dec_io_t *io) { return jpeg(io, NULL); }
static struct { char k[16]; uint8_t d[256]; size_t n; } s_nvs[8];
esp_err_t nvs_get_blob(int h, const char *k, void *d, size_t *n) { for (int i = 0; i < 8; i++) if (!strcmp(s_nvs[i].k, k)) { *n = s_nvs[i].n; memcpy(d, s_nvs[i].d, *n); return ESP_OK; } return ESP_ERR_NVS_NOT_FOUND; }
esp_err_t nvs_set_blob(int h, const char *k, const void *d, size_t n) { for (int i = 0; i < 8; i++) if (!s_nvs[i].k[0] || !strcmp(s_nvs[i].k, k)) { strcpy(s_nvs[i].k, k); memcpy(s_nvs[i].d, d, n); s_nvs[i].n = n; return ESP_OK; } return ESP_FAIL; }
/* voz y placa de mentira */
ajustes_t AJ = { .vol = 60, .brillo = 80, .juguete = 1 };
static carta_t s_carta; static voz_t s_voz; static uint32_t s_voz_fin; static int s_bat = 80;
int lolo_bateria(void) { return s_bat; }
bool lolo_cargando(void) { return false; }
voz_t voz_estado(void) { if (s_voz != VOZ_NADA && s_voz != VOZ_ESCUCHA && sim_ms > s_voz_fin) s_voz = VOZ_NADA; return s_voz; }
void voz_cancelar(void) { s_voz = VOZ_NADA; }
bool voz_eco(void) { s_voz = VOZ_ESCUCHA; return true; }
void voz_soltar(void) { s_voz = VOZ_HABLA; s_voz_fin = sim_ms + 1500; }
void voz_melodia(const nota_t *n, int k) { for (int i = 0; i < k; i++) if (n[i].ms <= 0) { printf("FALLA: nota sin duracion\n"); exit(1); } }
carta_t voz_carta(void) { return s_carta; }
static uint8_t s_dib[12000]; static int s_ndib, s_vista;      /* un dibujo de mentira; 0 = la carta es de voz */
bool voz_carta_dibujo(void) { return s_carta != CARTA_NO && s_ndib; }
int voz_carta_copiar(uint8_t *d, int max, int *id) { if (!voz_carta_dibujo() || s_ndib > max) return 0; *id = 7; memcpy(d, s_dib, s_ndib); return s_ndib; }
void voz_carta_vista(int id) { s_vista = id; s_carta = CARTA_OIDA; }
static void trazo(int color, int grosor, int n, float (*x)(float), float (*y)(float)) { s_dib[s_ndib++] = color; s_dib[s_ndib++] = grosor; s_dib[s_ndib++] = n & 255; s_dib[s_ndib++] = n >> 8; for (int i = 0; i < n; i++) { float k = i / (n - 1.f); s_dib[s_ndib++] = x(k); s_dib[s_ndib++] = y(k); } }
bool voz_carta_oir(void) { s_voz = VOZ_HABLA; s_voz_fin = sim_ms + 3000; s_carta = CARTA_OIDA; return true; }

static int s_fallas;
static void revisa(bool si, const char *que) { printf("%s %s\n", si ? "bien " : "FALLA", que); s_fallas += !si; }
static void foto(const char *n)
{
    char f[80]; snprintf(f, sizeof f, "%s.ppm", n); FILE *o = fopen(f, "wb"); fprintf(o, "P6 %d %d 255\n", LADO, LADO);
    for (int y = 0; y < LADO; y++) for (int x = 0; x < LADO; x++) { int c = __builtin_bswap16(s_panel[y * LADO + x]), dx = x - 233, dy = y - 233; if (dx * dx + dy * dy > 233 * 233) c = 0x4208; fputc((c >> 11) << 3, o); fputc((c >> 5 & 63) << 2, o); fputc((c & 31) << 3, o); }
    fclose(o);
}
static float s_golpe; static bool s_durmio;
static void pasa(int ms, bool toca, int x, int y)
{
    for (int i = 0; i < ms; i += 40) {
        sim_ms += 40;
        mov_dato(sim_ms, 0, s_golpe * sinf(sim_ms / 25.f), 1);
        mascota_tiempo(sim_ms, false); diario_rato(sim_ms, mascota_juega());
        if (mascota_llama() && !mascota_ocupada()) mascota_abrir(sim_ms);
        if (mascota_rato(sim_ms, toca, x, y)) { s_durmio = true; mascota_abrir(sim_ms); }
    }
}
static void espera(int ms) { pasa(ms, false, 0, 0); }
static void toca(int x, int y) { pasa(120, true, x, y); pasa(80, false, 0, 0); }
#include "guion.h"
int main(void)
{
    setenv("TZ", "<-05>5", 1); tzset(); srandom(7);
    if (pantalla_init()) return 1;
    guion();
    printf("%d fallas\n", s_fallas);
    return s_fallas > 0;
}
