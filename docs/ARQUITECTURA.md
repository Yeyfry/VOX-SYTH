# Arquitectura

```
VOX-SYTH/
├─ CMakeLists.txt                  proyecto completo; descarga el VST3 SDK si no se le da
├─ VERSION
├─ .github/workflows/build-vst3.yml   matriz Windows + Linux, y macOS universal, con el SDK en caché
├─ src/
│  ├─ dsp/                         no depende del SDK: se compila y se prueba solo
│  │  ├─ ChordAnalyzer             tempo, compases, chroma, acordes, tonalidad y bucle
│  │  ├─ AnalysisJob               hilo de análisis: archivo (WAV, MP3, FLAC) o sidechain
│  │  ├─ Chords                    acordes, notas, nombres y la progresión (POD de tamaño fijo)
│  │  ├─ PitchTracker              altura de la voz
│  │  ├─ VoiceEngine               portadora: lead, bajo, acorde, octavas, unísono y chorus
│  │  ├─ RobotVocoder              16, 20 o 24 bandas, seguidores, formantes y consonantes
│  │  ├─ FormantGlue               tono, control de dureza, saturación y compresor
│  │  ├─ Engine                    une todo; lo único que toca el hilo de audio
│  │  └─ Realtime.h                TripleBuffer, cola sin bloqueos y rampas
│  ├─ plugin/                      componente VST3, parámetros, estado y fábrica
│  └─ gui/                         ventana, panel A/B, pantalla, imágenes y letras
├─ external/                       miniaudio, stb (cabeceras sueltas)
├─ resources/                      imágenes del panel y tipografía, van dentro del plugin
├─ installer/                      Inno Setup (Windows) y pkgbuild (macOS)
└─ tests/                          pruebas de audio, del plugin entero y capturas
```

## Camino del audio

```
voz ─► INPUT ─► mono ─► altura ─► nota del acorde más cercana (LEAD) ─┐
                  │                                                    ▼
progresión + PPQ del host ─► acorde actual ─► VoiceEngine (portadora) ─► RobotVocoder ─► FormantGlue ─► nivel igual al de la voz ─► MIX ─► OUTPUT
```

**ChordAnalyzer.** Audio a 22.05 kHz. El tempo sale de la autocorrelación del flujo espectral con un peine de 1 a 16 pulsos. El chroma se calcula con FFT de 8192 puntos sobre los picos del espectro, con corrección de afinación (temas a 432 Hz o acelerados). Cada pulso se compara con 60 plantillas (12 notas × mayor, menor, 7, maj7, m7) más la nota del bajo, y un Viterbi elige la secuencia: cambiar de acorde cuesta menos al inicio del compás. Al final busca el bucle más corto que explica el tema.

**VoiceEngine.** Osciladores polyBLEP. VOICES son de 1 a 4 voces de unísono, desafinadas y repartidas en estéreo. +HARMONY añade las notas del acorde y +OCTAVE las octavas. Al cambiar de acorde, cada nota se desliza a la más cercana del siguiente.

**RobotVocoder.** Bandas de cuarto orden repartidas en escala logarítmica. TALK usa 20 y ataque rápido (se entiende más), GLASS 24 y agudos abiertos, THICK 16 y cuerpo en graves. Parte de las consonantes pasa como ruido filtrado para que la letra se entienda.

**FormantGlue.** FORMANT / TONE mueve los formantes ±0.42 octavas e inclina el tono. HARMONY / GLUE sube la saturación (tanh con antiderivada, sin aliasing audible) y el compresor rápido, y engrosa la portadora.

## Decisiones

**Latencia: 0 muestras.** El vocoder usa filtros IIR y no FFT por bloques, así que la voz se puede monitorear al grabar. El análisis de acordes sí necesita ventanas largas, pero ocurre antes o en otro hilo y nunca retrasa el audio.

**Nada bloquea el hilo de audio.** `process()` no reserva memoria, no usa mutex y no llama al sistema. Las pruebas lo comprueban contando las reservas de memoria: 0.

| Qué viaja | De | A | Cómo |
|---|---|---|---|
| parámetros | host | audio | cola del host; un atómico por parámetro, el bloque toma una copia |
| progresión | interfaz o análisis | audio | TripleBuffer de una estructura de tamaño fijo |
| beat del sidechain | audio | análisis | cola de un escritor y un lector; si se llena, se reinicia la escucha |
| onda y espectro | audio | interfaz | dos colas, que solo se llenan con la ventana abierta |
| medidores, notas, posición | audio | interfaz | atómicos |

**Un solo componente** (`SingleComponentEffect`). Procesador e interfaz comparten objeto, y la pantalla lee la onda y los medidores 30 veces por segundo sin pasar por mensajes del host.

**Sincronía.** El acorde se elige con `(PPQ − inicio) × escala`. La escala corrige un análisis a la mitad o al doble del tempo del proyecto. Funciona igual en reproducción, bucle y exportación.

**Panel idéntico en todos los sistemas.** Las letras se dibujan como vectores y las imágenes se reducen al tamaño exacto en píxeles de la ventana, también en pantallas Retina y 4K.
