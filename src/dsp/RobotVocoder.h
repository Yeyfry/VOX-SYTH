#pragma once
/*  Vocoder de canales: 16 (THICK), 20 (TALK) o 24 (GLASS) bandas de 4.º orden en estructura de arreglos (SoA), para que el
    compilador las procese de 4 en 4 u 8 en 8.
       voz ──► banco ──► seguidores de envolvente ──► desplazamiento de formantes ──┐
       portadora L/R ──► mismo banco ──► blanqueo parcial ──────────────── × ganancia ──► suma + consonantes
    El blanqueo parcial iguala las bandas donde la portadora tiene poca energía: es lo que hace que se entienda la letra.
    Filtros IIR: latencia cero.                                                                                               */
#include "Realtime.h"
#include "VoiceEngine.h"
#include <array>

namespace vox
{
class RobotVocoder
{
public:
    static constexpr int kMaxBands = 24, kMaxBlock = 64;
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** voice: modulador mono. L/R: portadora a la entrada, voz robótica a la salida. shift en octavas. n <= kMaxBlock */
    void process (const float* voice, float* L, float* R, int n, Mode, float shift) noexcept;
    static int bandsFor (Mode m) noexcept { return m == Mode::talk ? 20 : m == Mode::glass ? 24 : 16; }
    float bandLevel (int b) const noexcept { return shown[(size_t) b]; }

private:
    void design (Mode) noexcept;
    using Bank = std::array<float, kMaxBands>;
    struct Filter { alignas (32) Bank a1 {}, a2 {}, a3 {}, k {}; };
    struct State  { alignas (32) Bank s1 {}, s2 {}; };

    double sr = 48000;
    Mode current = Mode::thick;
    int bands = 16;  float perOctave = 3;
    Filter f;
    std::array<State, 2> voiceState;                     // dos etapas en serie
    std::array<std::array<State, 2>, 2> carrierState;    // canal, etapa
    alignas (32) Bank attack {}, release {}, env {}, smooth {}, smoothK {}, power {}, gain {}, gainStep {}, weight {}, shown {};
    float whiten = 0.6f, consonants = 0.4f, noiseMix = 0.1f, powerK = 0.01f;
    float hp1 = 0, hp2 = 0, hpK = 0.4f, noiseHp = 0, sibilance = 0;
    float fadeNow = 1;  Mode wanted = Mode::thick;
    int control = 0;
    uint32_t seed = 0x9e3779b9u;
};
} // namespace vox
