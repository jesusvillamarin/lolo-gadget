#pragma once
#include <stdbool.h>
#include <stdint.h>
#define VERSION "1.0.1"              /* la misma de la etiqueta en git */
/* Preferencias de Lolo. Se guardan solas en la memoria de la placa. */
typedef struct { uint8_t ver, vol, brillo, voz, largo, mic, dormir, boton, juguete; } ajustes_t;      /* los campos nuevos van al final: asi se conserva lo guardado */
extern ajustes_t AJ;
typedef enum { AJ_VOLUMEN, AJ_BRILLO, AJ_VOZ, AJ_LARGO, AJ_MIC, AJ_DORMIR, AJ_BOTON, AJ_JUGUETE } ajuste_t;
void ajustes_cargar(void);
/* Cambia un ajuste (lo recorta a su rango), lo aplica y lo guarda un momento despues. */
void ajustes_poner(ajuste_t a, int v);
int ajustes_leer(ajuste_t a);
void ajustes_rato(uint32_t t);
uint32_t ajustes_dormir_ms(void);            /* 0 = nunca */

void panel_abrir(uint32_t t);
/* Atiende el dedo y dibuja. Devuelve false cuando la persona sale. */
bool panel_rato(uint32_t t, bool toca, int x, int y);
typedef enum { PIDE_NADA, PIDE_MASCOTA, PIDE_PIN, PIDE_PANEL, PIDE_FOTO } pide_t;
pide_t panel_pide(void);                     /* lo que se eligio en el panel y debe hacer main.c; se lee una vez */
void panel_volcar(void);
void lolo_apagar(void);                      /* en main.c */
int lolo_bateria(void);
bool lolo_cargando(void);
