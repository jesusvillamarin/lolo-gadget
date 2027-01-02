#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Lo que Lolo lleva en el dia y lo que va ganando, mas el plan que papa pone desde el panel. */
typedef struct { int16_t hora; uint8_t n, paso[6]; } rutina_t;       /* hora en minutos del dia; -1 = sin aviso */
typedef struct {
    uint8_t ver, etapa;                      /* etapa de la planta: 0 a 3 */
    int8_t cabeza, cara;                     /* disfraz puesto, o -1 */
    uint8_t rut[2], premios, juego;          /* de hoy: rutinas hechas, stickers ganados, gano algun juego */
    uint16_t stickers, seg, pasos, hoy, perdon;      /* seg jugados, hoy = cuidados, perdon = minutos extra dados con el PIN */
    uint32_t cuidado;
    int32_t dia;                             /* AAAAMMDD; 0 = aun no se sabe */
    uint16_t limite, extra; int32_t extra_dia; int16_t noche[2];
    rutina_t r[2];
    uint16_t espera;                         /* minutos encendida desde que se acabo el tiempo, sin saber la fecha. Los campos nuevos van al final */
    uint8_t regalados;                       /* disfraces que regalo papa, un bit cada uno */
} diario_t;
extern diario_t DI;
void diario_cargar(void);
void diario_guardar(void);
void diario_rato(uint32_t t, bool jugando);      /* siempre; cuenta el tiempo y cambia de dia */
int diario_minuto(void);                     /* minuto del dia, o -1 sin hora */
bool diario_descanso(void);                  /* se acabo el tiempo de hoy, o es hora de dormir */
bool diario_noche(void);                     /* es la hora de dormir que puso papa */
int diario_falta(void);                      /* segundos que quedan, o -1 sin limite */
void diario_perdonar(void);                  /* papa la volvio a prestar: diez minutos mas */
void diario_cuidar(int puntos);
int diario_crecio(void);                     /* la etapa nueva, una vez; -1 si no */
int diario_sticker(void);                    /* gana uno al azar, hasta dos al dia; -1 si no toca */
int diario_disfraz(void);                    /* el disfraz que se acaba de desbloquear, una vez; -1 si no */
bool diario_tiene(int disfraz);
bool diario_regalo(bool disfraz, int n);     /* papa se lo regala; false si ya lo tenia o no existe */
void diario_avisar(void);                    /* que el estado salga ya */
int diario_cuantos(void);                    /* stickers que tiene */
bool diario_pasos(int n);                    /* suma pasos; true cada vez que completa cien */
int diario_toca(void);                       /* la rutina cuya hora llego hace menos de una hora y aun no se ha mostrado; -1 si ninguna */
void diario_avisada(int rutina);
void diario_plan(const char *json);
bool diario_novedad(void);                   /* algo cambio y vale la pena contarlo al servidor; una vez */
void diario_contar(char *o, size_t n, bool juguete);      /* el mensaje "estado" */
