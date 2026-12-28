# Parámetros y estado

| id | Nombre en el host | Rango | De fábrica | En el panel |
|---|---|---|---|---|
| 0 | Input | −24 a +24 dB | 0 | INPUT |
| 1 | Output | −24 a +24 dB | 0 | OUTPUT |
| 2 | Robot / Mix | 0 a 100 % | 75 % | ROBOT / MIX. A 0 % la salida es idéntica a la entrada, bit a bit |
| 3 | Formant / Tone | DARK 100 a BRIGHT 100 | 0 | FORMANT / TONE |
| 4 | Harmony / Glue | 0 a 100 % | 45 % | HARMONY / GLUE, de SOFT a THICK |
| 5 | Mode | TALK, GLASS, THICK | THICK | MODE |
| 6 | Voices | 1 a 4 | 2 | VOICES (modo B) |
| 7 | Chorus | Off, On | On | CHORUS (modo B) |
| 8 | +Octave | Off, On | Off | +OCTAVE (modo B) |
| 9 | +Harmony | Off, On | On | +HARMONY (modo B) |
| 10 | Follow Voice | Off, On | On | menú del título. Off: el lead canta la nota fundamental |
| 11 | View A/B | A, B | A | palanca A / B. No es automatizable |
| 12 | Bypass | Off, On | Off | el del host y el menú del título |

Los id no cambian entre versiones: son los que guardan los proyectos y la automatización.

**Entradas:** voz (mono o estéreo), sidechain para el beat (mono o estéreo) y notas MIDI. **Salida:** estéreo, o mono si la voz entra en mono.

## Modos A y B

Son dos vistas del mismo instrumento: **A/B no altera el sonido**, y los controles que A no muestra (VOICES, CHORUS, +OCTAVE, +HARMONY) conservan su valor.

- **A:** onda en vivo (blanco: la voz que entra; rosa: lo que sale), espectro de ambas y acordes como botones.
- **B:** cada acorde con sus notas en piano roll, cabezal de reproducción y controles de voces.

Con más de cuatro acordes, la pantalla avanza de cuatro en cuatro.

## Lo que se guarda en el proyecto

`getState` escribe, en little-endian:

| Bloque | Contenido |
|---|---|
| cabecera | `VOXS`, versión del formato (1) |
| parámetros | cantidad y pares id (int32) + valor normalizado (double), incluida la vista A/B |
| ventana | tamaño (float) |
| armonía | acorde sostenido, número de acordes, tonalidad, origen (fábrica, archivo, sidechain), BPM, confianza, posición de inicio en PPQ |
| acordes | por cada uno: nota (0 a 11), tipo (0 a 4), duración en pulsos. De aquí sale el piano roll de B |
| silueta | 450 bytes con la forma del beat, si se analizó uno |

Al cargar, todo se lee y se comprueba antes de aplicar nada: un estado dañado se rechaza entero y el plugin sigue como estaba. Un parámetro que falte (proyecto de otra versión) toma su valor de fábrica. El archivo de audio no se guarda, solo el resultado del análisis.
