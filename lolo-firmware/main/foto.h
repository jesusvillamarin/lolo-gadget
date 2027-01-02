#pragma once
#include <stdbool.h>
/* Disparador de camara por Bluetooth: para el iPhone es un control que sube el volumen, y con eso la camara toma la foto.
 * El Bluetooth solo existe mientras el modo esta abierto. Todo se llama desde la misma tarea. */
bool foto_abrir(void);      /* enciende el Bluetooth y se anuncia como "Lolo"; false si no hay memoria */
void foto_cerrar(void);     /* desconecta y libera todo; se puede llamar dos veces */
int foto_estado(void);      /* 0 apagado, 1 esperando al telefono, 2 listo para disparar */
bool foto_disparar(void);   /* presiona y suelta, sin esperar; false si no esta listo */
void foto_olvidar(void);    /* borra los telefonos emparejados */
