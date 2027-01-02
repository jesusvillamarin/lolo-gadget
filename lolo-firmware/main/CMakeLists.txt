set(FRASE "")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../pruebas/frase.adpcm")
    set(FRASE "../pruebas/frase.adpcm")     # solo para pruebas; se borra al terminar
endif()
idf_component_register(SRCS "main.c" "pantalla.c" "red.c" "voz.c" "ajustes.c" "movimiento.c" "mascota.c" "juegos.c" "cosas.c" "diario.c" "dibujo.c" "sonidos.c" "candado.c" "foto.c" INCLUDE_DIRS "." EMBED_FILES "../assets/iconos.bin" ${FRASE}
    REQUIRES esp_wifi esp_pm nvs_flash esp_http_server esp_netif esp_event esp_partition esp_timer esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_lcd esp_mm lwip mbedtls bt)
