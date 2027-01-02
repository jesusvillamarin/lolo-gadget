#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#define LADO 466
typedef struct { uint16_t cp; int8_t x, y; uint8_t w, h, av; uint32_t off; } glifo_t;
typedef struct { const uint8_t *px; const glifo_t *g; int n; int centro; } fuente_t;
typedef struct { const uint8_t *px; int lado; } icono_t;          /* RGB565 y transparencia */
typedef enum { PEGA_NADA, PEGA_CABEZA, PEGA_CARA } pega_t;
/* x, y: el centro, en la pantalla. Pegado al personaje, el corrimiento desde la coronilla (ahi se apoya la base) o desde el centro de la cara. */
typedef struct { int x, y, pct, alfa; const icono_t *ic; pega_t pega; } adorno_t;
static inline adorno_t suelto(int x, int y, int pct, int alfa, const icono_t *ic) { return (adorno_t){ x, y, pct, alfa, ic, PEGA_NADA }; }
typedef struct { int ini, total, lleno; uint32_t rgb, fondo; } tramo_t;      /* grados desde arriba, sentido horario */
typedef enum { A_REPOSO, A_ESCUCHA, A_PIENSA, A_HABLA, A_FELIZ, A_DUERME, A_MIRA, A_MAREO, A_COME, A_TRISTE, A_MIMO, A_TOTAL } anim_t;

esp_err_t pantalla_init(void);
void pantalla_brillo(int pct);
/* Apaga el panel de verdad. Para volver: despertar, esperar 60 ms y mostrar. */
void pantalla_dormir(void);
void pantalla_despertar(void);
void pantalla_mostrar(void);
void pantalla_limpiar(void);
/* Dibuja un cuadro del personaje y lo envia. Devuelve false si no se pudo decodificar. */
bool pantalla_cuadro(anim_t a, uint32_t ms);
/* El personaje mirando hacia un lado: x a la derecha, y hacia abajo, de -1 a 1. */
bool pantalla_mirada(float x, float y);
/* El mismo cuadro, agrandado o encogido y sin borrar lo de afuera: para que se infle. pct hasta INFLA_MAX. */
#define INFLA_MAX 112
bool pantalla_inflada(anim_t a, uint32_t ms, int pct);
/* Renglon centrado en y; borra lo que habia. Texto vacio = solo borrar. */
void pantalla_texto(int y, const char *s, const fuente_t *f, uint32_t rgb);
/* Como pantalla_texto, pero si no cabe se desliza segun el tiempo ms. */
void pantalla_texto_largo(int y, const char *s, const fuente_t *f, uint32_t rgb, uint32_t ms);
/* Arco del borde, en grados desde arriba y en sentido horario. ancho = 0 lo borra. */
void pantalla_arco(int inicio, int ancho, uint32_t rgb);
/* Lo que se dibuja encima del personaje desde el proximo cuadro. n = 0 lo quita. */
void pantalla_adornos(const adorno_t *a, int n);
/* Boton redondo de radio r con un icono; pct es el tamano del icono. */
void pantalla_boton(int cx, int cy, int r, uint32_t fondo, const icono_t *ic, int pct);
void pantalla_tramos(const tramo_t *a, int n);
void pantalla_qr(const char *texto);
/* Lienzo: se dibuja todo y se envia de una vez con lienzo_enviar(). Lo que cae fuera se recorta. */
void lienzo_borrar(void);
void lienzo_texto(int cx, int y, const char *s, const fuente_t *f, uint32_t rgb, uint32_t fondo);
void lienzo_disco(int cx, int cy, int r, uint32_t rgb);
void lienzo_icono(int cx, int cy, const icono_t *ic, int pct, int alfa);
void lienzo_barra(int x, int y, int w, int h, uint32_t rgb);
/* Anillo del borde: el tramo entero en color fondo y encima los primeros 'ancho' grados en rgb. */
void lienzo_anillo(int inicio, int ancho, uint32_t rgb, int total, uint32_t fondo);
/* Un tramo de linea gruesa con puntas redondas. */
void lienzo_trazo(int x0, int y0, int x1, int y1, int r, uint32_t rgb);
void lienzo_enviar(void);
void lienzo_enviar_parte(int x, int y, int w, int h);      /* solo ese rectangulo; se recorta a la pantalla */
void lienzo_volcar(const char *nombre);     /* para pruebas: imprime la pantalla a media resolucion */
const fuente_t *fuente_titulo(void);
const fuente_t *fuente_grande(void);
const fuente_t *fuente_hora(void);
const fuente_t *fuente_texto(void);
