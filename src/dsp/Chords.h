#pragma once
/*  Vocabulario armónico compartido por el análisis, las voces, el estado y la pantalla. Todo es POD de tamaño fijo:
    así una progresión completa puede viajar al hilo de audio en un TripleBuffer, sin punteros ni reservas.          */
#include <array>
#include <cstdint>
#include <string>

namespace vox
{
enum class Quality : uint8_t { major, minor, dom7, maj7, min7, none };
constexpr int kQualities = 5;

struct Chord
{
    int8_t root = 0;                         // 0 = C ... 11 = B
    Quality quality = Quality::none;
    bool valid() const noexcept { return quality != Quality::none; }
    bool operator== (const Chord& o) const noexcept { return root == o.root && quality == o.quality; }
    /** Semitonos sobre la fundamental; -1 = no usado. */
    std::array<int, 4> intervals() const noexcept
    {
        switch (quality)
        {
            case Quality::major: return { 0, 4, 7, -1 };
            case Quality::minor: return { 0, 3, 7, -1 };
            case Quality::dom7:  return { 0, 4, 7, 10 };
            case Quality::maj7:  return { 0, 4, 7, 11 };
            case Quality::min7:  return { 0, 3, 7, 10 };
            case Quality::none:  break;
        }
        return { -1, -1, -1, -1 };
    }
};

struct Segment { Chord chord; float beats = 4; };

constexpr int kMaxSegments = 32;
struct Progression
{
    std::array<Segment, kMaxSegments> seg {};
    int32_t count = 0;
    int8_t  keyRoot = 0;
    bool    keyMinor = true;
    float   bpm = 0;
    float   confidence = 0;                  // 0..1, qué tan claros fueron los acordes
    double  anchor = 0;                      // PPQ del proyecto donde empieza el primer acorde
    uint8_t source = 0;                      // 0 = de fábrica, 1 = archivo, 2 = sidechain
    float totalBeats() const noexcept { float t = 0; for (int i = 0; i < count; ++i) t += seg[(size_t) i].beats; return t; }
    /** Índice del acorde que suena en una posición del bucle y cuánto lleva sonando (0..1). */
    int at (double beat, float* phase = nullptr) const noexcept
    {
        const double total = totalBeats();
        if (count <= 0 || total <= 0) { if (phase) *phase = 0; return -1; }
        beat = beat - total * (double) (int64_t) (beat / total);
        if (beat < 0) beat += total;
        for (int i = 0; i < count; ++i)
        {
            const double len = seg[(size_t) i].beats;
            if (beat < len) { if (phase) *phase = (float) (beat / len); return i; }
            beat -= len;
        }
        if (phase) *phase = 1;
        return count - 1;
    }
};

/** Notas MIDI del acorde con el bajo alrededor de C3, igual que en la vista de piano roll. Devuelve cuántas son. */
int voicing (const Chord&, std::array<int, 4>& notes) noexcept;
std::string chordName (const Chord&, int keyRoot, bool keyMinor, bool prettyFlat = false);
std::string noteName (int midi, int keyRoot, bool keyMinor, bool withOctave = true, bool prettyFlat = false);
/** Nota de un acorde en el pentagrama: cada una sube una tercera de letra (en A7 la tercera es C#, no Db). step: C3 = 21. */
struct StaffNote { int midi = 0, step = 0; std::string name; };
int staffNotes (const Chord&, int keyRoot, bool keyMinor, std::array<StaffNote, 4>&);
std::string keyName (int root, bool minor);
/** Cm7 - Abmaj7 - Fm7 - G7 en Cm a 128: el punto de partida, antes de analizar nada. */
Progression defaultProgression() noexcept;
} // namespace vox
