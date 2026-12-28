#include "Chords.h"

namespace vox
{
int voicing (const Chord& c, std::array<int, 4>& notes) noexcept
{
    const auto iv = c.intervals();
    const int bass = (c.root >= 5 ? 36 : 48) + c.root;        // F2..E3: el acorde queda cerca del registro de una voz
    int n = 0;
    for (int i : iv) if (i >= 0) notes[(size_t) n++] = bass + i;
    return n;
}

static bool useFlats (int root, bool minor) noexcept
{
    // tonalidades que se escriben con bemoles: F, Bb, Eb, Ab, Db y sus relativas menores, más Cm, Gm, Fm...
    const int major = minor ? (root + 3) % 12 : root;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}
static std::string pitchName (int pc, bool flats, bool pretty)
{
    static const char* sharp[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flat[]  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    const char* const* names = flats ? flat : sharp;
    std::string s = names[((pc % 12) + 12) % 12];
    if (pretty && s.size() == 2 && s[1] == 'b') s = s.substr (0, 1) + "\xE2\x99\xAD";
    return s;
}
std::string noteName (int midi, int root, bool minor, bool octave, bool pretty)
{
    auto s = pitchName (midi, useFlats (root, minor), pretty);
    if (octave) s += std::to_string (midi / 12 - 1);
    return s;
}
std::string chordName (const Chord& c, int root, bool minor, bool pretty)
{
    if (! c.valid()) return "-";
    static const char* suffix[] { "", "m", "7", "maj7", "m7" };
    return pitchName (c.root, useFlats (root, minor), pretty) + suffix[(int) c.quality];
}
std::string keyName (int root, bool minor) { return pitchName (root, useFlats (root, minor), false) + (minor ? "m" : ""); }

Progression defaultProgression() noexcept
{
    Progression p;
    p.seg[0] = { { 0, Quality::min7 }, 4 };  p.seg[1] = { { 8, Quality::maj7 }, 4 };
    p.seg[2] = { { 5, Quality::min7 }, 4 };  p.seg[3] = { { 7, Quality::dom7 }, 4 };
    p.count = 4;  p.keyRoot = 0;  p.keyMinor = true;  p.bpm = 128;  p.confidence = 1;
    return p;
}
} // namespace vox
