# VOX-SYTH

Vocoder armónico de **THE HEADQUARTERS**. Escucha tu beat, reconoce sus acordes, la tonalidad y el BPM, y convierte la voz en un robot cálido que canta siempre dentro de esos acordes.

VST3 para **Windows 10/11 (64 bits)**, **macOS 10.15 o superior (Apple Silicon e Intel)** y Linux. Hecho en C++20 directamente sobre el VST3 SDK oficial, sin JUCE. Latencia: 0 muestras.

| Modo A | Modo B |
|---|---|
| ![Modo A](docs/img/modo-a.png) | ![Modo B](docs/img/modo-b.png) |

## Instalar

En la pestaña **Actions**, abre la última ejecución en verde y baja hasta **Artifacts**.

- **Windows:** `VOX-SYTH-Instalador-Windows.exe`. Si aparece SmartScreen: *Más información > Ejecutar de todas formas* (el instalador no lleva firma de pago).
- **macOS:** `VOX-SYTH-Instalador-macOS.pkg`. La primera vez: *Ajustes del Sistema > Privacidad y seguridad > Abrir igualmente*.
- **Linux:** descomprime `VOX-SYTH-Linux.tar.gz` en `~/.vst3`.

Después, vuelve a escanear los plugins en tu DAW.

## Usar en cuatro pasos

1. Pon VOX-SYTH como efecto en la **pista de voz**.
2. Dale tu beat: **arrastra un WAV, MP3 o FLAC** sobre la ventana, o pulsa **ANALYZE BEAT**. También puede escucharlo por **sidechain** mientras suena.
3. Comprueba los acordes en la pantalla. Si alguno no es el correcto, **clic derecho** sobre él para cambiar nota, tipo o duración.
4. Sube **ROBOT / MIX** y elige el carácter en **MODE**.

Si los acordes van corridos, reproduce la canción y haz **clic en el acorde que está sonando**: pasa a empezar en ese compás. Con el proyecto parado, el mismo clic lo deja sostenido para probar.

| Gesto | Qué hace |
|---|---|
| Arrastrar, rueda | mueve la perilla (con Shift, fino) |
| Doble clic | valor de fábrica |
| Palanca A / B | cambia de vista; el sonido no cambia |
| Clic en **VOX-SYTH** | sonidos de fábrica, seguir la melodía, bypass y tamaño de ventana |
| Notas MIDI | mandan sobre los acordes detectados mientras las mantienes |

## Qué analiza bien y qué no

El análisis se probó con canciones sintéticas de acordes conocidos (con batería, bajo, melodía, desafinadas y de 84 a 174 BPM). Reconoce acordes mayores, menores, 7, maj7 y m7. Un acorde más complejo (9, sus4, disminuido) se muestra como el más parecido de esos cinco. Mezclas muy densas o sin instrumentos armónicos pueden confundirlo: para eso está el clic derecho.

## Compilar

GitHub Actions compila Windows, macOS y Linux en cada cambio (`.github/workflows/build-vst3.yml`). En tu equipo:

```
cmake -S . -B build
cmake --build build --config Release --target VOX-SYTH
```

El VST3 SDK se descarga solo. El resultado queda en `build/VST3/Release/VOX-SYTH.vst3`.

## Versión para el navegador

`tools/build_preview.sh` compila este mismo motor a WebAssembly y arma en `preview/dist` una página para probarlo sin DAW.

## Documentación

- [Arquitectura y decisiones](docs/ARQUITECTURA.md): módulos, hilos, latencia
- [Parámetros y estado A/B](docs/PARAMETROS.md): lista completa y formato guardado
- [Plan de pruebas](docs/PLAN-DE-PRUEBAS.md): señales, resultados y lista para tu DAW

## Licencias de terceros

VST3 SDK (MIT) y VSTGUI (BSD), de Steinberg; miniaudio y stb (dominio público / MIT); tipografía Roboto (SIL OFL, `resources/VoxPanel-OFL.txt`). VST es una marca registrada de Steinberg Media Technologies GmbH.
