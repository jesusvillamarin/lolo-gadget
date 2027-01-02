#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Lo que la placa siente: si la levantan, la agitan, la inclinan o la dejan boca abajo.
 * Solo usa el acelerometro del QMI8658; el giroscopio gasta mucho mas y no hace falta. */
bool mov_iniciar(void *bus);                 /* i2c_master_bus_handle_t; false si el sensor no responde */
void mov_rato(uint32_t t);                   /* lee el sensor; se llama en cada vuelta, tambien dormida */
/* Una lectura, en g y vista de frente: x a la derecha, y arriba, z hacia quien mira. Aparte para probarla en el computador. */
void mov_dato(uint32_t t, float x, float y, float z);
bool mov_levantada(void);                    /* true una vez: estaba quieta y la pusieron mirando a alguien */
bool mov_agitada(void);                      /* true una vez por sacudida */
bool mov_sacudiendo(void);                   /* true mientras la siguen agitando */
bool mov_boca_abajo(void);
bool mov_calmada(void);                      /* sin golpes ni pasos en el ultimo segundo */
float mov_fuerza(void);                      /* que tanto se mueve ahora, en g; quieta en la mano queda por debajo de 0,1 */
int mov_pasos(void);                         /* pasos dados desde la ultima vez que se pregunto */
void mov_mirar(float *x, float *y);          /* hacia donde se inclino: -1 a 1, y crece hacia abajo */
void mov_centrar(void);                      /* la posicion de ahora pasa a ser "derecha" */
void mov_olvidar(void);                      /* lo que venia pasando ya no cuenta para levantarla */
