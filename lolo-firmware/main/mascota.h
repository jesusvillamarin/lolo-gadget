#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Modo mascota: Lolo como juguete. No envia nada a internet: lo que oye lo repite la placa misma.
 * Nunca se muere ni se enferma; si le falta algo, se pone triste y el icono correspondiente late. */
void mascota_cargar(void);
void mascota_abrir(uint32_t t);              /* vuelve a dibujar todo y saluda */
/* Atiende el dedo y dibuja. Devuelve true cuando se quedo dormida. */
bool mascota_rato(uint32_t t, bool toca, int x, int y);
void mascota_tiempo(uint32_t t, bool dormida);      /* pasa el hambre, el animo y el sueno; se llama siempre */
void mascota_hablar(bool si);                /* el boton: escucha mientras se mantiene y luego repite */
void mascota_agitada(void);
bool mascota_atras(void);                    /* sale del juego; false si no habia ninguno */
bool mascota_ocupada(void);                  /* jugando, comiendo o hablando: no dormirse */
void mascota_callar(void);
void mascota_guardar(void);                  /* ya, por ejemplo antes de apagar */
void mascota_volcar(void);
