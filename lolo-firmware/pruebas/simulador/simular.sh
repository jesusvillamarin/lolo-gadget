#!/bin/sh
# Corre la mascota en el computador y guarda fotos de la pantalla. Uso: pruebas/simulador/simular.sh CARPETA
# Necesita libjpeg (brew install jpeg-turbo).
set -e
aqui=$(cd "$(dirname "$0")" && pwd); raiz=$(cd "$aqui/../.." && pwd); sale=${1:?falta la carpeta}; h="$sale/h"
mkdir -p "$h"
for f in bsp/display bsp/esp-bsp driver/gpio esp_check esp_heap_caps esp_jpeg_common esp_jpeg_dec esp_lcd_panel_io esp_lcd_panel_ops esp_log esp_partition esp_random esp_timer esp_err freertos/FreeRTOS freertos/semphr freertos/task nvs qrcode; do
    mkdir -p "$h/$(dirname $f)"; echo '#include "esp.h"' > "$h/$f.h"
done
j=$(brew --prefix jpeg-turbo 2>/dev/null || echo /usr)
m="$raiz/main"
cc -g -O1 -fsanitize=address,undefined -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-const-variable -Wno-deprecated-declarations -Dtime=sim_time -DRAIZ="\"$raiz\"" -I"$h" -I"$aqui" -I"$m" -I"$j/include" -I"$raiz/managed_components/espressif__cjson/cJSON" \
    "$aqui/simulador.c" "$m/pantalla.c" "$m/mascota.c" "$m/juegos.c" "$m/cosas.c" "$m/dibujo.c" "$m/diario.c" "$m/sonidos.c" "$m/movimiento.c" "$raiz/managed_components/espressif__cjson/cJSON/cJSON.c" \
    -L"$j/lib" -ljpeg -lm -o "$sale/simulador"
cd "$sale" && ./simulador
