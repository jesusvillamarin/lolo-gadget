#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Teclado del PIN de papa: cuatro digitos. que: 0 = pedir el PIN, 1 = crear uno (lo pide dos veces). */
void candado_abrir(uint32_t t, int que);
/* Atiende el dedo y dibuja. 0 = sigue, 1 = correcto o creado, -1 = cancelado. */
int candado_rato(uint32_t t, bool toca, int x, int y);
/* Ya hay un PIN guardado. Si la memoria no se puede leer dice que si, para no dejar crear otro. */
bool candado_hay(void);
void candado_volcar(void);                  /* para pruebas: imprime cada estado del teclado */
