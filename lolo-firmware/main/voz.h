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
/* Mensajes grabados por papa desde el panel. Llegan solos y se guardan en la memoria de la placa. */
typedef enum { CARTA_NO, CARTA_OIDA, CARTA_NUEVA } carta_t;
carta_t voz_carta(void);
bool voz_carta_oir(void);                    /* la reproduce; al terminar entera avisa al servidor */
/* Un dibujo llega por la misma cola: se copia, y al terminar de mostrarlo se avisa. */
bool voz_carta_dibujo(void);
int voz_carta_copiar(uint8_t *d, int max, int *id);      /* bytes, o 0 si no es un dibujo */
void voz_carta_vista(int id);
int voz_regalo(int *tipo, int *n);           /* el numero del regalo que llego, una vez, o 0; tipo 0 sticker, 1 disfraz */
void voz_recibio(int id);                    /* ya quedo guardado: el servidor manda el siguiente */
uint32_t voz_conexion(void);                 /* cambia cada vez que se conecta */
bool voz_informar(const char *json);         /* el estado; reemplaza al que aun no salio */
bool voz_plan(char *o, size_t n);            /* el plan de papa, una vez, cuando llega */
int voz_sonar(void);                         /* 1 o 0 una vez cuando piden que suene o que se calle; -1 si nada */
bool voz_codigo(char *codigo, size_t n, char *url, size_t m);      /* la respuesta a "enlazar", una vez */
void voz_fuerte(bool si);                    /* para encontrarla: suena duro aunque sea juguete */
bool voz_olvido(void);                       /* true una vez, cuando el servidor borro la memoria */
bool voz_aviso(char *o, size_t n);           /* el servidor quiere contar algo: copia el texto y lo borra */
void voz_callada(bool si);                    /* boca abajo: los avisos llegan solo como texto */
bool voz_orden(int *ajuste, int *valor);     /* cambio de ajuste pedido hablando */
/* Que tan fuerte suena ahora lo que entra o sale, de 0 a 100. */
int voz_nivel(void);
/* Copia la ultima frase entendida, o el ultimo error (y lo borra). */
void voz_oido(char *o, size_t n);
bool voz_error(char *o, size_t n);
