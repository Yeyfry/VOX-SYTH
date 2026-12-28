#pragma once
/*  Une todo. Es el único objeto que toca el hilo de audio.
      entrada ─► INPUT ─► [modulador mono] ─► altura ─► nota lead ─┐
                                │                                   ▼
      progresión (TripleBuffer) ─► acorde según el PPQ ─► VoiceEngine ─► RobotVocoder ─► FormantGlue ─► nivel igualado ─► MIX ─► OUTPUT
    Latencia: 0 muestras. process() no reserva memoria, no bloquea y no llama al sistema.                                          */
#include "Chords.h"
#include "FormantGlue.h"
#include "PitchTracker.h"
#include "Realtime.h"
#include "RobotVocoder.h"
#include "VoiceEngine.h"

namespace vox
{
struct Settings
{
    float inputDb = 0, outputDb = 0;
    float mix = 0.75f;                       // ROBOT / MIX 0..1
    float formant = 0;                       // -1 DARK .. 1 BRIGHT
    float glue = 0.45f;                      // 0 SOFT .. 1 THICK
    Mode  mode = Mode::thick;
    int   voices = 2;
    bool  chorus = true, octave = false, harmony = true;
    bool  follow = true;                     // el lead sigue la altura de la voz
    bool  bypass = false;
};
struct Transport { bool playing = false, hasBeat = false; double beat = 0, bpm = 0; };

/** Lo que lee la interfaz: solo atómicos. */
struct Telemetry
{
    std::array<std::atomic<float>, 2> in {}, out {};          // pico del último bloque
    std::atomic<int>   segment { 0 };
    std::atomic<float> phase { 0 };                            // 0..1 dentro del acorde
    std::atomic<uint64_t> notesLow { 0 }, notesHigh { 0 };     // máscara de notas MIDI 0-63 y 64-127 que suenan
    std::atomic<bool>  playing { false }, sidechain { false }, midi { false };
    std::atomic<float> bpm { 0 }, reduction { 0 };
    std::atomic<double> beat { 0 };                            // posición del proyecto, en negras
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate) noexcept;                 // puede llamarse muchas veces; tampoco reserva
    void reset() noexcept;
    void process (const float* const* in, int inChannels, const float* const* side, int sideChannels,
                  float* const* out, int outChannels, int n, const Settings&, const Transport&) noexcept;
    void noteOn (int pitch) noexcept;                          // MIDI opcional: manda sobre la progresión
    void noteOff (int pitch) noexcept;
    void allNotesOff() noexcept { heldCount = 0; }

    void setProgression (const Progression& p) noexcept { progression.publish (p); }       // hilo de mensajes
    std::atomic<int> manual { 0 };                             // acorde elegido a mano cuando el host está parado

    // Captura del sidechain para el análisis en vivo
    std::atomic<bool> listening { false };
    SpscFifo sideFifo;
    std::atomic<double> captureBeat { 0 }, captureBpm { 0 };   // posición del proyecto en la primera muestra capturada
    std::atomic<bool> captureStarted { false }, capturePlaying { false };
    std::atomic<bool> captureBroken { false };                 // el transporte saltó o la cola se llenó: hay que empezar de nuevo

    // Osciloscopio y espectro: solo se llenan con la ventana abierta
    std::atomic<bool> scopeOn { false };
    SpscFifo scopeIn, scopeOut;
    Telemetry telemetry;

private:
    static constexpr int kChunk = VoiceEngine::kMaxBlock;
    void chunk (const float* const* in, int inCh, float* const* out, int outCh, int n, const Settings&) noexcept;
    void chooseNotes (const Settings&) noexcept;

    double sr = 48000;
    TripleBuffer<Progression> progression;
    PitchTracker pitch;
    VoiceEngine carrier;
    RobotVocoder vocoder;
    FormantGlue glue;
    Smoothed inGain, outGain, wet, dry, active;
    std::array<int, 4> notes {};  int noteCount = 0;  Chord chordNow;
    std::array<int, 8> held {};   int heldCount = 0;
    float lead = -1;
    float modPower = 0, wetPower = 0, levelNow = 1;
    std::array<std::array<float, kChunk>, 2> x {}, w {}, d {};
    std::array<float, kChunk> mono {}, tap {};
    std::array<float, 2> peakIn {}, peakOut {};
    float gate = 0;
    double sideExpected = 0;
    bool idle = true, fresh = true;
};
} // namespace vox
