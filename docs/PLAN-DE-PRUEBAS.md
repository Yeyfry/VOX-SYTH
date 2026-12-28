# Plan de pruebas

## Automáticas, en cada compilación

`vox_tests` (audio, sin interfaz):

| Prueba | Señal | Criterio |
|---|---|---|
| Acordes, KEY y BPM | 7 temas sintéticos con bombo, caja, hi-hat, bajo y melodía, 84 a 174 BPM, desafinados hasta 25 cents | BPM ±0.3 (o la mitad exacta), más del 90 % de los pulsos con el acorde correcto, tonalidad correcta |
| Bucles exportados | un solo bucle de 4 compases a 94, 102 y 128 BPM: justo, con cola y con el relleno del MP3 | los 4 acordes, empezando en el primero |
| Fragmentos | 20 recortes de 8 a 21 s desde puntos arbitrarios | más del 90 % correcto |
| Afinación | voz sintética en D sobre Cm7 | el robot canta C o E♭, nunca D |
| Altura | voz de A2 a F5 | más del 93 % de los bloques con la nota correcta |
| Volumen | los tres modos al 100 % | a menos de 3 dB de la voz original |
| Silencio | la voz se detiene | la salida cae por debajo de −80 dBFS |
| MIX 0 % y bypass | voz | diferencia exactamente 0 |
| Clics | cambio brusco de modo, voces, acorde, mezcla y tono | sin ráfagas en agudos |
| Tiempo real | valores al azar, 44.1 a 192 kHz, bloques de 1 a 1500, mono y estéreo | sin NaN y 0 reservas de memoria |
| Sidechain | beat que empieza a mitad de un compás, y un salto del transporte | acordes en su sitio |

`vox_panel` (plugin entero): ratón, automatización, guardar y cargar, 4000 estados dañados, textos de los parámetros, y audio + interfaz + análisis + guardado a la vez. También genera las capturas.

Después pasan el **validator de Steinberg** y **pluginval nivel 10**. En Windows se instala, actualiza, carga y desinstala el `.exe`.

## En tu DAW

| | Prueba | Debe pasar |
|---|---|---|
| 1 | Insertar en la pista de voz, MIX al 0 % | la voz suena igual que sin plugin |
| 2 | Arrastrar un beat del que conoces los acordes | KEY, BPM y acordes correctos en pocos segundos |
| 3 | Reproducir desde el compás 1 | el acorde encendido coincide con el beat |
| 4 | Clic en otro acorde mientras suena | la progresión se realinea a ese compás |
| 5 | Mandar el beat al sidechain, *Listen to the sidechain* | LISTENING, y acordes tras unos 8 s |
| 6 | Cambiar A / B sonando | ningún cambio de sonido |
| 7 | Automatizar ROBOT / MIX y MODE | sin clics |
| 8 | Guardar, cerrar y abrir el proyecto | mismos acordes, controles y vista |
| 9 | Exportar | igual que en reproducción |
| 10 | Buffer de 64 y 1024 muestras | sin cortes; latencia informada: 0 |
