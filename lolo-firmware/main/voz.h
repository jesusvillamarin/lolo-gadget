#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum { VOZ_NADA, VOZ_ESCUCHA, VOZ_PIENSA, VOZ_HABLA } voz_t;
void voz_iniciar(void);
bool voz_conectada(void);
voz_t voz_estado(void);
void voz_dormir(bool si);                    /* apaga el audio mientras la pantalla esta apagada */
/* Empieza a escuchar; si estaba hablando, se calla. false si no hay servidor. */
bool voz_escuchar(void);
/* Graba sin enviar nada a internet; al soltar, la placa misma lo repite con voz aguda. */
bool voz_eco(void);
void voz_soltar(void);
/* Cuanto lleva sin decir palabras nuevas, segun el servidor (0 sin conexion), y si ya dijo alguna en este turno. */
uint32_t voz_silencio(void);
bool voz_dijo_algo(void);
void voz_cancelar(void);
void voz_volumen(int pct);
void voz_microfono(int nivel);               /* sensibilidad: 0 baja, 1 media, 2 alta */
void voz_tono(void);                         /* un toque corto, para oir el volumen elegido */
typedef struct { int16_t hz, ms; } nota_t;   /* hz 0 = silencio, negativo = ruido (mas cerca de 0, mas grave) */
void voz_melodia(const nota_t *n, int cuantas);      /* n debe seguir existiendo mientras suena */
void voz_muestra(void);                      /* presenta la voz elegida en los ajustes */
bool voz_pedir(const char *json);            /* orden suelta al servidor; false si no hay conexion */
bool voz_olvido(void);                       /* true una vez, cuando el servidor borro la memoria */
bool voz_aviso(char *o, size_t n);           /* el servidor quiere contar algo: copia el texto y lo borra */
void voz_callada(bool si);                    /* boca abajo: los avisos llegan solo como texto */
bool voz_orden(int *ajuste, int *valor);     /* cambio de ajuste pedido hablando */
/* Que tan fuerte suena ahora lo que entra o sale, de 0 a 100. */
int voz_nivel(void);
/* Copia la ultima frase entendida, o el ultimo error (y lo borra). */
void voz_oido(char *o, size_t n);
bool voz_error(char *o, size_t n);
