#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "pantalla.h"
/* Lo que se abre desde la mascota y toma toda la pantalla hasta que termina. */
typedef struct { uint32_t t; bool toca, baja; int x, y; } dedo_t;      /* baja: acaba de apoyarse */
typedef enum { E_SIGUE, E_SALE, E_GANA } fin_t;
typedef struct { void (*abrir)(uint32_t t); fin_t (*rato)(const dedo_t *d); } escena_t;
extern const escena_t BURBUJAS, ESTATUAS, RESPIRAR;      /* juegos.c */
extern const escena_t RUTINA, DISFRAZ, ALBUM;            /* cosas.c */
extern const escena_t DIBUJO;                            /* dibujo.c; no es parte del juego: se puede ver aunque este descansando */
/* Un menu de tres discos. Devuelve 0 a 2 al tocar uno, -1 si se cierra, -2 mientras tanto. */
void trio_abrir(uint32_t t, const icono_t *const ic[3], const uint32_t fondo[3]);
int trio_rato(const dedo_t *d);
/* La rutina que toca ahora (0 manana, 1 noche), o -1 si no se sabe la hora. */
int rutina_cual(void);
void rutina_elegir(int cual);                /* la proxima vez que se abra, sera esta */
bool rutina_viva(uint32_t t);                /* se durmio a la mitad hace poco: al despertar se retoma */
void rutina_dejar(void);                     /* salio con el boton: no se retoma sola, pero conserva el paso */
/* Agrega a la lista lo que lleva puesto: sombrero o planta, y gafas. Devuelve cuantos quedan. */
int vestir(adorno_t *a, int n, bool cabeza);
