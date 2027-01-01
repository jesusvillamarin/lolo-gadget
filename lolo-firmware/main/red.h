#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef enum { RED_PORTAL, RED_CONECTANDO, RED_LISTA, RED_GUARDADA } red_estado_t;
void red_iniciar(void);
red_estado_t red_estado(void);
/* Nombre y clave de la red temporal de Lolo, y el texto para su codigo QR. */
const char *red_ap_nombre(void);
const char *red_ap_clave(void);
const char *red_ap_qr(void);
/* true una sola vez si la ultima clave fallo. */
bool red_hubo_error(void);
/* Nombre de la red en uso, o vacio. */
void red_nombre(char *o, size_t n);
/* Abre una pagina en la red de siempre para agregar el punto de acceso del celular. false si no hay Wi-Fi. */
bool red_pagina_abrir(void);
void red_pagina_cerrar(void);
int red_pagina(void);                        /* 0 cerrada, 1 abierta, 2 ya guardo */
const char *red_pagina_url(void);
/* Reinicia y abre la red temporal para agregar otra; las guardadas se conservan. */
void red_agregar(void);
/* Sale sin agregar nada, si ya habia una red guardada. */
void red_salir(void);
