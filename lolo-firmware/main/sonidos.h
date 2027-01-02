#pragma once
/* Melodias cortas del modo mascota. */
typedef enum { S_HOLA, S_NO, S_RISA, S_MORDISCO, S_RICO, S_RONRON, S_MAREO, S_FIESTA, S_CUNA, S_LISTO, S_TOQUE, S_CORREO, S_QUIETO, S_UY, S_INSPIRA, S_SOPLA, S_PASOS, S_BOSTEZO, S_ALARMA, S_CALLA, S_TOTAL } sonido_t;
void suena(sonido_t s);
void suena_escala(int grado);                /* una nota, cada vez mas aguda */
int suena_baile(int desde);                  /* un trozo de musica de baile; devuelve cuanto dura en ms */
