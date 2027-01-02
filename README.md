# Lolo

Un personaje de bolsillo que escucha, habla y siente cuando lo mueven, en una placa [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://www.waveshare.com/esp32-s3-touch-amoled-1.75.htm). Proyecto personal y experimental.

| Carpeta | Qué es |
|---|---|
| `lolo-firmware/` | Programa de la placa (C, ESP-IDF 6.0.3) |
| `personajes/` | Cápsula (actual) y ajolote, en Blender |
| `lolo-3d/`, `prototipo-agente/` | Primeros modelos y prototipo web, con datos de ejemplo |

La voz necesita un servidor propio, que **no está incluido** en este repositorio. Sin él funcionan la pantalla, los ajustes y los movimientos.

## Instalar en la placa
Copia `lolo-firmware/main/servidor_local.ejemplo.h` como `servidor_local.h` y complétalo. Ese archivo no se sube a git.

```sh
cd lolo-firmware && . ~/esp/esp-idf-v6/export.sh && idf.py build
idf.py -p PUERTO flash                # la primera vez
```

Para actualizar sin perder el Wi-Fi ni los ajustes:

```sh
cd build && python -m esptool --chip esp32s3 -p PUERTO -b 921600 write-flash 0x20000 lolo.bin 0x820000 ../assets/anim.bin
```

## Modo mascota
En Ajustes > Modo mascota. La primera vez se crea un PIN de 4 números.

| Gesto | Qué hace |
|---|---|
| Tocar la manzana o la luna | Come o duerme |
| Tocar la pelota | Burbujas, estatuas o respirar |
| Tocar la mochila | Rutina, disfraces o álbum de stickers |
| Tocar el sobre | Reproduce un mensaje de papá, o muestra un dibujo suyo trazo a trazo |
| Acariciarlo o tocarlo | Mimos y risas |
| Mantener el botón de arriba y hablar | Repite lo que oye, sin enviarlo a ninguna parte |
| Agitarlo | Se marea |
| Mantener los dos botones 2 segundos | Pide el PIN para salir |

Si se olvida el PIN, `idf.py erase-flash` lo borra junto con el Wi-Fi y los ajustes.

## Probar sin la placa
```sh
lolo-firmware/pruebas/simulador/simular.sh /tmp/lolo     # macOS, con brew install jpeg-turbo
```

Corre la mascota de verdad con un dedo simulado, revisa lo que pasa y guarda fotos de la pantalla.

## Animaciones e iconos
```sh
blender -b -P personajes/capsula/capsula.py -- anim personajes/capsula/frames
cd lolo-firmware && uv run --with pillow --with numpy tools/empacar.py ../personajes/capsula/frames
cd .. && blender -b -P personajes/capsula/capsula.py -- puntos lolo-firmware/main      # dónde van sombreros y gafas
cd lolo-firmware && uv run --with pillow tools/iconos.py
```

## Versiones
Cada versión instalada lleva una etiqueta (`v0.8`) y su entrada en [CHANGELOG.md](CHANGELOG.md). El número es el mismo que se ve en Ajustes > Estado.

La tipografía Figtree se usa bajo la licencia SIL Open Font License (`lolo-firmware/assets/Figtree-OFL.txt`).
