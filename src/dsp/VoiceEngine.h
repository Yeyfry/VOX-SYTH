#pragma once
/*  Portadora: el "instrumento" que la voz hace hablar.
      LEAD     nota del acorde más cercana a lo que se canta (así el robot sigue la melodía y nunca desafina)
      BASS     fundamental del acorde
      CHORD    hasta 4 notas del acorde (+HARMONY)
      OCTAVE   el lead una octava abajo, y también arriba en GLASS (+OCTAVE)
    Cada nota suena con 1-4 voces de unísono desafinadas y repartidas en estéreo. Al cambiar de acorde las notas se
    deslizan a la más cercana del siguiente, sin cortes. Osciladores polyBLEP, todo de tamaño fijo.                     */
#include "Realtime.h"
#include <array>

namespace vox
{
enum class Mode : int { talk, glass, thick };

struct CarrierSettings
{
    Mode  mode = Mode::thick;
    int   voices = 2;                        // 1..4
    bool  octave = false, harmony = true, chorus = true;
    float amount = 0.5f;                     // HARMONY / GLUE
    float drift = 1.0f;
};

class VoiceEngine
{
public:
    static constexpr int kLead = 0, kBass = 1, kChord = 2, kOctDown = 6, kOctUp = 7, kSlots = 8, kUnison = 4, kMaxBlock = 64;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** Notas MIDI (con decimales) que deben sonar. lead < 0 = sin lead todavía. */
    void setNotes (const int* chord, int count, float lead) noexcept;
    void render (float* left, float* right, int n, const CarrierSettings&) noexcept;       // n <= kMaxBlock
    float slotNote (int slot) const noexcept  { return target[(size_t) slot]; }
    float slotLevel (int slot) const noexcept { return level[(size_t) slot]; }

private:
    float noise() noexcept { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (int32_t) seed * 4.6566129e-10f; }
    struct Osc { float phase = 0, phase2 = 0, lfo = 0, lfoInc = 0; };

    double sr = 48000;
    std::array<std::array<Osc, kUnison>, kSlots> osc {};
    std::array<float, kSlots> note {}, target {}, level {}, goal {};
    std::array<bool, kSlots> alive {};
    std::array<float, kUnison> unison {};
    std::array<float, 3> shape { 0, 0, 1 };                                    // mezcla suave entre los tres caracteres
    int chordCount = 0;
    uint32_t seed = 0x51ed27u;

    static constexpr int kDelay = 4096;
    std::array<std::array<float, kDelay>, 2> delay {};
    int write = 0;  float chorusPhase = 0, chorusMix = 0;
};
} // namespace vox
