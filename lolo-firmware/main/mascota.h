#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Modo mascota: Lolo como juguete. Lo que oye no sale de la placa: lo repite ella misma.
 * Nunca se muere ni se enferma; si le falta algo, se pone triste y el icono correspondiente late. */
void mascota_cargar(void);
void mascota_abrir(uint32_t t);              /* vuelve a dibujar todo y saluda */
/* Atiende el dedo y dibuja. Devuelve true cuando se quedo dormida. */
bool mascota_rato(uint32_t t, bool toca, int x, int y);
void mascota_tiempo(uint32_t t, bool dormida);      /* pasa el hambre, el animo y el sueno; se llama siempre */
void mascota_regalo(bool disfraz, int n);    /* lo regalo papa: se lo muestra apenas pueda */
bool mascota_llama(void);                    /* llego la hora de una rutina; sigue en true hasta que mascota_abrir() la muestre */
void mascota_hablar(bool si);                /* el boton: escucha mientras se mantiene y luego repite */
void mascota_agitada(void);
bool mascota_atras(void);                    /* sale del juego o del menu; false si no habia ninguno */
bool mascota_ocupada(void);                  /* jugando, comiendo o hablando: no dormirse */
bool mascota_juega(void);                    /* lo que cuenta para el limite: la rutina y los mensajes de papa no */
void mascota_callar(void);
void mascota_guardar(void);                  /* ya, por ejemplo antes de apagar */
void mascota_valores(int v[3]);              /* comida, animo y sueno, de 0 a 100 */
