/*  Pruebas de VOX-SYTH sin audio real: señales sintéticas con respuesta conocida.
    Uso:  voxsyth_tests            todas las pruebas
          voxsyth_tests wav <dir>  además escribe ejemplos .wav para escucharlos                                         */
#include "../src/dsp/AnalysisJob.h"
#include "Signals.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <new>

static thread_local bool watching = false;
static std::atomic<int> allocations { 0 };
void* operator new (std::size_t n) { if (watching) ++allocations; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void  operator delete (void* p) noexcept { std::free (p); }
void  operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace vox;
namespace
{
int failures = 0;
void check (bool ok, const std::string& what, const std::string& detail = {})
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << (detail.empty() ? "" : "  [" + detail + "]") << std::endl;
    failures += ok ? 0 : 1;
}
std::string fix (double v, int d = 1) { char b[64]; std::snprintf (b, sizeof b, "%.*f", d, v); return b; }
using Vec = std::vector<float>;
struct Stereo { Vec l, r; };

Chord C (int root, Quality q) { return { (int8_t) root, q }; }
std::string text (const Progression& p) { std::string s; for (int i = 0; i < p.count; ++i) s += (i ? " " : "") + chordName (p.seg[(size_t) i].chord, p.keyRoot, p.keyMinor) + ":" + fix (p.seg[(size_t) i].beats, 0); return s; }

Stereo run (Engine& e, const Vec& in, const Settings& s, double sr, int block, bool play = true, double bpm = 128, const Vec* side = nullptr, std::function<void (int)> each = {})
{
    Stereo o { Vec (in.size()), Vec (in.size()) };
    Transport t;  t.playing = play;  t.hasBeat = play;  t.bpm = bpm;
    for (size_t p = 0; p < in.size(); p += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, in.size() - p);
        if (each) each ((int) p);
        t.beat = (double) p / sr * bpm / 60;
        const float* i2[2] { in.data() + p, in.data() + p };  const float* s2[1] { side ? side->data() + p : nullptr };  float* o2[2] { o.l.data() + p, o.r.data() + p };
        watching = true;  e.process (i2, 2, s2, side ? 1 : 0, o2, 2, n, s, t);  watching = false;
    }
    return o;
}
double rms (const Vec& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (b - a)); }
double peak (const Vec& v, size_t a = 0) { double m = 0; for (size_t i = a; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i])); return m; }
/** Salto más brusco en agudos (cuarta diferencia) en una zona: un clic lo dispara. */
double burst (const Vec& v, size_t a, size_t b) { double w = 0; for (size_t p = a; p + 96 < b; p += 48) { double s = 0; for (size_t i = p; i < p + 96; ++i) { const double d = v[i] - 4.0 * v[i - 1] + 6.0 * v[i - 2] - 4.0 * v[i - 3] + v[i - 4]; s += d * d; } w = std::max (w, std::sqrt (s / 96) / 16); } return w; }
/** Energía de una frecuencia (Goertzel) en una ventana de Hann. */
double tone (const Vec& v, size_t a, size_t n, double hz, double sr) { double re = 0, im = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (signals::tau * (double) i / (double) n), p = signals::tau * hz * (double) i / sr; re += v[a + i] * w * std::cos (p); im += v[a + i] * w * std::sin (p); } return std::hypot (re, im) / (double) n * 4; }

//==============================================================================
void testAnalysis()
{
    std::cout << "Analisis de acordes, tonalidad y BPM" << std::endl;
    using Q = Quality;
    struct Case { const char* name; double bpm; std::vector<Segment> seg; const char* key; double cents, lead; };
    const std::vector<Case> cases {
        { "Cm7 Abmaj7 Fm7 G7",        128, { { C (0, Q::min7), 4 }, { C (8, Q::maj7), 4 }, { C (5, Q::min7), 4 }, { C (7, Q::dom7), 4 } }, "Cm", 0, 0 },
        { "Am F C G (desafinado 25)",  96, { { C (9, Q::minor), 4 }, { C (5, Q::major), 4 }, { C (0, Q::major), 4 }, { C (7, Q::major), 4 } }, "Am", 25, 0.31 },
        { "Dm7 G7 Cmaj7 Am7",          84, { { C (2, Q::min7), 4 }, { C (7, Q::dom7), 4 }, { C (0, Q::maj7), 4 }, { C (9, Q::min7), 4 } }, "C", 0, 0.5 },
        { "Fm Db Ab Eb",              140, { { C (5, Q::minor), 4 }, { C (1, Q::major), 4 }, { C (8, Q::major), 4 }, { C (3, Q::major), 4 } }, "Fm", -15, 0 },
        { "Bm G D A",                 174, { { C (11, Q::minor), 4 }, { C (7, Q::major), 4 }, { C (2, Q::major), 4 }, { C (9, Q::major), 4 } }, "Bm", 0, 0.2 },
        { "Gm Eb (2 tiempos) Bb F",   100, { { C (7, Q::minor), 4 }, { C (3, Q::major), 2 }, { C (10, Q::major), 2 }, { C (5, Q::major), 4 }, { C (7, Q::minor), 4 } }, "Gm", 0, 0 },
        { "Em C (dos acordes)",       110, { { C (4, Q::minor), 4 }, { C (0, Q::major), 4 } }, "Em", 0, 0 } };
    const ChordAnalyzer a;
    double worstSeconds = 0;  int chordsOk = 0, chordsAll = 0;
    for (const auto& c : cases)
    {
        signals::BeatSpec b;  b.bpm = c.bpm;  b.seg = c.seg;  b.detuneCents = c.cents;  b.lead = c.lead;  b.seconds = 45;
        const auto x = signals::beat (b);
        AnalysisInput in;  in.mono = x.data();  in.length = x.size();  in.sampleRate = b.sr;
        const auto t0 = std::chrono::steady_clock::now();
        const auto r = a.analyse (in);
        worstSeconds = std::max (worstSeconds, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        // compara pulso a pulso con lo que de verdad suena
        double total = 0; for (auto& g : c.seg) total += g.beats;
        int ok = 0, all = 0, root = 0;
        for (double t = c.lead + 2; t < 40; t += 0.25)
        {
            Progression truth; truth.count = (int) c.seg.size(); for (size_t i = 0; i < c.seg.size(); ++i) truth.seg[i] = c.seg[i];
            const auto want = truth.seg[(size_t) truth.at ((t - c.lead) * c.bpm / 60)].chord;
            const int g = r.ok ? r.progression.at ((t - r.firstDownbeat) * r.progression.bpm / 60) : -1;
            ++all;  if (g >= 0) { ok += r.progression.seg[(size_t) g].chord == want; root += r.progression.seg[(size_t) g].chord.root == want.root; }
        }
        chordsOk += ok;  chordsAll += all;
        const auto key = keyName (r.progression.keyRoot, r.progression.keyMinor);
        check (r.ok && (std::abs (r.progression.bpm - c.bpm) < 0.3 || std::abs (r.progression.bpm * 2 - c.bpm) < 0.6) && ok > 0.9 * all, c.name, key + " (esperada " + c.key + "), " + fix (r.progression.bpm, 1) + " BPM, acordes " + fix (100.0 * ok / all, 0) + " %, " + text (r.progression) + ", confianza " + fix (r.progression.confidence, 2));
        check (key == c.key, "  tonalidad", key);
    }
    check (worstSeconds < 6, "Tarda poco", fix (worstSeconds, 2) + " s para 45 s de musica");
    {   // bucles exportados: exactos, con cola de reverb y con el relleno que añade el MP3 al principio
        signals::BeatSpec b;  b.seg = { { C (2, Q::min7), 4 }, { C (10, Q::maj7), 4 }, { C (7, Q::min7), 4 }, { C (9, Q::dom7), 4 } };  std::string bad;
        for (double bpm : { 94.0, 102.0, 128.0 }) for (double tail : { 0.0, 0.05, 1.2 }) for (double pad : { 0.0, 0.03 })
        {
            const double lap = 16 * 60 / bpm;  b.bpm = bpm;  b.lead = pad;  b.seconds = lap + pad;  auto x = signals::beat (b);  x.resize (x.size() + (size_t) (tail * b.sr), 0.0f);
            AnalysisInput in;  in.mono = x.data();  in.length = x.size();  in.sampleRate = b.sr;
            const auto r = a.analyse (in);
            if (std::abs (r.progression.bpm - bpm) > 0.6 || r.progression.count != 4 || ! (r.progression.seg[0].chord == b.seg[0].chord) || std::abs (r.firstDownbeat - pad) > 0.06) bad += fix (bpm, 0) + "/" + fix (tail, 2) + "/" + fix (pad, 2) + ": " + text (r.progression) + " @" + fix (r.firstDownbeat, 2) + "  ";
        }
        check (bad.empty(), "Un solo bucle de 4 compases, justo o con cola", bad);
    }
    {   // recortes cortos: como lo que se ha oído a los pocos segundos de escuchar
        signals::BeatSpec b;  b.bpm = 128;  b.seg = cases[0].seg;  b.seconds = 40;  const auto x = signals::beat (b);  std::string bad;
        for (double from : { 1.0, 3.3, 6.0, 9.7 }) for (double len : { 8.0, 9.5, 12.0, 16.0, 21.0 })
        {
            AnalysisInput in;  in.mono = x.data() + (size_t) (from * b.sr);  in.length = (size_t) (len * b.sr);  in.sampleRate = b.sr;  in.knownBpm = 128;  const double at = from * 128 / 60;  in.firstBeat = std::fmod (4 - std::fmod (at, 4.0), 4.0) * 60 / 128;
            const auto r = a.analyse (in);  int ok = 0, all = 0;
            for (double t = in.firstBeat + 0.2; t < len - 1; t += 0.25) { const int g = r.progression.at ((t - r.firstDownbeat) * 128 / 60); ++all; ok += g >= 0 && r.progression.seg[(size_t) g].chord == b.seg[(size_t) ((int) ((t + from) * 128 / 60 / 4) % 4)].chord; }
            if (ok < 0.9 * all) bad += fix (from) + "+" + fix (len) + ":" + fix (100.0 * ok / all, 0) + "% ";
        }
        check (bad.empty(), "Fragmentos de 8 a 21 s desde cualquier punto", bad);
    }
    { Vec z (44100 * 6, 0.0f); AnalysisInput in; in.mono = z.data(); in.length = z.size(); check (! a.analyse (in).ok, "El silencio no inventa acordes"); }
    { std::array<float, 12> c { 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0 }, b { 1 }; const auto r = ChordAnalyzer::matchTemplate (c, b); check (r == C (0, Q::min7), "Plantilla: C Eb G Bb = Cm7", chordName (r, 0, true)); }
}

void testVoicing()
{
    std::cout << "Notas y nombres" << std::endl;
    const auto p = defaultProgression();
    std::string all;
    for (int i = 0; i < 4; ++i) { std::array<int, 4> n {}; const int c = voicing (p.seg[(size_t) i].chord, n); all += chordName (p.seg[(size_t) i].chord, 0, true) + "="; for (int k = 0; k < c; ++k) all += noteName (n[(size_t) k], 0, true) + " "; }
    check (all == "Cm7=C3 Eb3 G3 Bb3 Abmaj7=Ab2 C3 Eb3 G3 Fm7=F2 Ab2 C3 Eb3 G7=G2 B2 D3 F3 ", "Igual que en la imagen del modo B", all);
    std::string spelled;  std::array<StaffNote, 4> n;
    for (int i = 0; i < 4; ++i) { const int c = staffNotes (p.seg[(size_t) i].chord, 0, true, n); for (int k = 0; k < c; ++k) spelled += n[(size_t) k].name + " "; }
    const int c = staffNotes (C (9, Quality::dom7), 2, true, n);  for (int k = 0; k < c; ++k) spelled += n[(size_t) k].name + " ";
    check (spelled == "C3 Eb3 G3 Bb3 Ab2 C3 Eb3 G3 F2 Ab2 C3 Eb3 G2 B2 D3 F3 A2 C#3 E3 G3 ", "Las notas de cada acorde se escriben por terceras (A7 lleva C#)", spelled);
}

void testVoice()
{
    std::cout << "Voz robotica" << std::endl;
    constexpr double sr = 48000;
    const auto v = signals::voice (sr, 8, { 60, 62, 63, 67, 65, 63, 62, 60 });
    const char* names[] { "TALK", "GLASS", "THICK" };
    for (int m = 0; m < 3; ++m)
    {
        Engine e;  e.prepare (sr);  Settings s;  s.mix = 1;  s.mode = (Mode) m;
        const auto o = run (e, v, s, sr, 256);
        const double diff = 20 * std::log10 (rms (o.l, 96000, o.l.size()) / rms (v, 96000, v.size()));
        check (std::abs (diff) < 3.0 && peak (o.l) < 1.2, std::string (names[m]) + ": mismo volumen que la voz", fix (diff) + " dB, pico " + fix (peak (o.l), 2));
        // las bandas siguen a la voz: silencio en la entrada = silencio en la salida
        Vec q (v);  std::fill (q.begin() + 192000, q.end(), 0.0f);  Engine e2;  e2.prepare (sr);  const auto z = run (e2, q, s, sr, 256);
        check (rms (z.l, 192000 + 24000, z.l.size()) < 1.0e-4, "  calla cuando la voz calla", fix (20 * std::log10 (rms (z.l, 216000, z.l.size()) + 1e-12), 0) + " dBFS");
    }
    {   // lo que canta sale afinado al acorde: Cm7 y la voz en D (62) -> C o Eb, nunca D
        Engine e;  e.prepare (sr);  Settings s;  s.mix = 1;  s.harmony = false;  s.chorus = false;  s.voices = 1;  s.mode = Mode::talk;
        const auto d = signals::voice (sr, 3, { 62.2 }, false);  const auto o = run (e, d, s, sr, 128, false);
        const double c = tone (o.l, 96000, 32768, signals::hz (60), sr), dd = tone (o.l, 96000, 32768, signals::hz (62.2), sr), eb = tone (o.l, 96000, 32768, signals::hz (63), sr);
        check (std::max (c, eb) > 8 * dd, "La melodia se afina al acorde", "C " + fix (20 * std::log10 (c)) + ", D " + fix (20 * std::log10 (dd)) + ", Eb " + fix (20 * std::log10 (eb)) + " dB");
    }
    {   // +HARMONY y +OCTAVE añaden de verdad sus notas
        auto level = [&] (bool harmony, bool octave, double midi, double sung = 60) { Engine e; e.prepare (sr); Settings s; s.mix = 1; s.harmony = harmony; s.octave = octave; s.chorus = false; s.voices = 1; s.mode = Mode::talk;
            const auto d = signals::voice (sr, 3, { sung }, false); const auto o = run (e, d, s, sr, 128, false); return 20 * std::log10 (tone (o.l, 96000, 32768, signals::hz (midi), sr) + 1e-9); };
        const double h0 = level (false, false, 55), h1 = level (true, false, 55), o0 = level (false, false, 55, 67), o1 = level (false, true, 55, 67);
        check (h1 > h0 + 12, "+HARMONY anade las notas del acorde", "G3 " + fix (h0) + " -> " + fix (h1) + " dB");
        check (o1 > o0 + 12, "+OCTAVE anade la octava grave", "G3 " + fix (o0) + " -> " + fix (o1) + " dB");
    }
    {   // formantes: BRIGHT mueve la energia hacia arriba
        auto centroid = [&] (float f) { Engine e; e.prepare (sr); Settings s; s.mix = 1; s.formant = f; const auto o = run (e, v, s, sr, 256); double a = 0, b = 0; for (double hz = 150; hz < 7000; hz *= 1.06) { double t = 0; for (int k = 0; k < 6; ++k) t += tone (o.l, 100000 + (size_t) k * 30000, 8192, hz, sr); a += t * std::log2 (hz); b += t; } return std::exp2 (a / b); };
        const double d = centroid (-1), n = centroid (0), b = centroid (1);
        check (d < n * 0.92 && b > n * 1.08, "FORMANT: DARK < centro < BRIGHT", fix (d, 0) + " / " + fix (n, 0) + " / " + fix (b, 0) + " Hz");
    }
    {   // voces: mas anchura estereo
        auto side = [&] (int voices) { Engine e; e.prepare (sr); Settings s; s.mix = 1; s.voices = voices; s.chorus = false; s.harmony = false; const auto o = run (e, v, s, sr, 256); double m = 0, d = 0; for (size_t i = 96000; i < o.l.size(); ++i) { const double a = o.l[i] + o.r[i], b = o.l[i] - o.r[i]; m += a * a; d += b * b; } return 100 * d / (m + d); };
        const double a = side (1), b = side (4);
        check (b > a + 5, "VOICES 4 abre el estereo", "Side " + fix (a) + " % -> " + fix (b) + " %");
    }
    {   // seguimiento de altura
        PitchTracker p;  p.prepare (sr);  int good = 0, all = 0;
        for (double m : { 45.0, 50.0, 57.0, 62.0, 69.0, 74.0, 77.0 }) { const auto d = signals::voice (sr, 1.0, { m }, false); p.reset(); for (size_t i = 0; i + 256 <= d.size(); i += 256) { p.push (d.data() + i, 256); if (i > 12000) { ++all; good += p.voiced() && std::abs (p.note() - m) < 0.6; } } }
        check (good > 0.93 * all, "Altura de la voz, de A2 a F5", fix (100.0 * good / all, 0) + " % correcto");
    }
}

void testSafety()
{
    std::cout << "Mezcla, bypass y cambios" << std::endl;
    constexpr double sr = 48000;
    const auto v = signals::voice (sr, 3, { 60, 63, 67 });
    auto same = [&] (const Settings& s, const char* what) { Engine e; e.prepare (sr); const auto o = run (e, v, s, sr, 333); double d = 0; for (size_t i = 0; i < v.size(); ++i) d = std::max (d, (double) std::max (std::abs (o.l[i] - v[i]), std::abs (o.r[i] - v[i]))); check (d == 0, what); };
    { Settings s; s.mix = 0; same (s, "ROBOT / MIX al 0 %: salida identica a la entrada, bit a bit"); }
    { Settings s; s.mix = 1; s.bypass = true; same (s, "Bypass: salida identica a la entrada"); }

    const auto held = signals::voice (sr, 4, { 57 }, false, 0.3f);
    auto trial = [&] (const char* what, Settings a, Settings b, bool chord = false)
    {
        Engine e;  e.prepare (sr);  auto s = a;
        const auto o = run (e, held, s, sr, 128, false, 120, nullptr, {});
        Engine e2;  e2.prepare (sr);  Stereo r { Vec (held.size()), Vec (held.size()) };
        Transport t;  const size_t at = 96000;
        for (size_t p = 0; p < held.size(); p += 128) { if (p == at && chord) e2.manual = 1; const float* i2[2] { held.data() + p, held.data() + p }; float* o2[2] { r.l.data() + p, r.r.data() + p }; e2.process (i2, 2, nullptr, 0, o2, 2, (int) std::min<size_t> (128, held.size() - p), p < at ? a : b, t); }
        const double base = std::max (burst (r.l, 60000, at - 500), burst (r.l, at + 30000, r.l.size())), now = burst (r.l, at - 200, at + 20000);
        check (now < base * 2.0, what, "rafaga " + fix (20 * std::log10 (now), 0) + " dB, reposo " + fix (20 * std::log10 (base), 0) + " dB");
    };
    Settings s;  s.mix = 1;
    { auto b = s; b.mode = Mode::talk;  trial ("Cambio de MODE sin clic", s, b); }
    { auto b = s; b.mode = Mode::glass; trial ("Cambio a GLASS sin clic", s, b); }
    { auto b = s; b.voices = 4; b.octave = true; trial ("VOICES y +OCTAVE sin clic", s, b); }
    { auto b = s; b.harmony = false; b.chorus = false; trial ("Quitar +HARMONY y CHORUS sin clic", s, b); }
    { auto b = s; b.mix = 0; trial ("MIX de 100 a 0 sin clic", s, b); }
    { auto b = s; b.formant = 1; b.glue = 1; trial ("FORMANT y GLUE de golpe sin clic", s, b); }
    trial ("Cambio de acorde sin clic", s, s, true);
}

void testRealtime()
{
    std::cout << "Tiempo real" << std::endl;
    std::mt19937 rng (9);  std::uniform_real_distribution<float> u (0, 1);
    bool finite = true;  allocations = 0;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (int ch : { 1, 2 })
        {
            Engine e;  watching = true;  e.prepare (sr);  watching = false;  Settings s;  Transport t;
            for (int k = 0; k < 200; ++k)
            {
                const int n = 1 + (int) (u (rng) * 1500);  static float a[2][1600], c[2][1600], o[2][1600];
                for (int i = 0; i < n; ++i) for (int j = 0; j < 2; ++j) { a[j][i] = (k % 13 == 0) ? 0.0f : 2 * u (rng) - 1; c[j][i] = 2 * u (rng) - 1; }
                s.mix = u (rng); s.formant = 2 * u (rng) - 1; s.glue = u (rng); s.mode = (Mode) (int) (u (rng) * 2.99f); s.voices = 1 + (int) (u (rng) * 3.99f); s.chorus = u (rng) > 0.5f; s.octave = u (rng) > 0.5f; s.harmony = u (rng) > 0.5f; s.inputDb = 48 * u (rng) - 24; s.bypass = u (rng) > 0.9f;
                t.playing = u (rng) > 0.3f; t.hasBeat = true; t.bpm = 60 + 140 * u (rng); t.beat = 400 * u (rng) - 8;
                if (k % 17 == 0) e.noteOn (40 + (int) (30 * u (rng))); 
                if (k % 23 == 0) e.allNotesOff(); e.listening = k % 2 == 0; e.scopeOn = true;
                const float* i2[2] { a[0], a[1] }; const float* s2[2] { c[0], c[1] }; float* o2[2] { o[0], o[1] };
                watching = true;  e.process (i2, ch, s2, 2, o2, ch, n, s, t);  watching = false;
                for (int j = 0; j < ch; ++j) for (int i = 0; i < n; ++i) finite = finite && std::isfinite (o[j][i]) && std::abs (o[j][i]) < 200;
            }
        }
    check (finite, "Cambios al azar, 44.1 a 192 kHz, mono y estereo, bloques de 1 a 1500");
    check (allocations == 0, "process() y prepare() no reservan memoria", std::to_string (allocations.load()) + " reservas");
    const auto v = signals::voice (48000, 10, { 60, 62, 63, 67 });
    for (int block : { 32, 512 })
    {
        Engine e;  e.prepare (48000);  Settings s;  s.mix = 1;  s.voices = 4;  s.octave = true;  s.mode = Mode::glass;
        const auto t0 = std::chrono::steady_clock::now();  run (e, v, s, 48000, block);
        const double pc = 10 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        check (pc < 25, "CPU peor caso (GLASS, 4 voces, todo encendido), bloque " + std::to_string (block), fix (pc, 1) + " % de un nucleo");
    }
}

void testJob (const std::string& dir)
{
    std::cout << "Archivo y sidechain" << std::endl;
    signals::BeatSpec b;  b.bpm = 128;  b.seconds = 32;  const auto d = defaultProgression();  for (int i = 0; i < 4; ++i) b.seg.push_back (d.seg[(size_t) i]);
    const auto x = signals::beat (b);
    // WAV de 16 bits con tildes y espacios en el nombre
    const std::string path = dir + "/vox beat ñandú.wav";
    const std::filesystem::path real (std::u8string (path.begin(), path.end()));       // en Windows, el nombre UTF-8 pasa a UTF-16
   #if defined(_WIN32)
    FILE* f = _wfopen (real.c_str(), L"wb");
   #else
    FILE* f = std::fopen (real.c_str(), "wb");
   #endif
    if (f != nullptr)
    {
        const uint32_t n = (uint32_t) x.size() * 2, sr = 44100, bytes = sr * 2, riff = 36 + n, sz = 16;  const uint16_t one = 1, two = 2, sixteen = 16;
        std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f); std::fwrite (&sz, 4, 1, f); std::fwrite (&one, 2, 1, f); std::fwrite (&one, 2, 1, f); std::fwrite (&sr, 4, 1, f); std::fwrite (&bytes, 4, 1, f); std::fwrite (&two, 2, 1, f); std::fwrite (&sixteen, 2, 1, f); std::fwrite ("data", 1, 4, f); std::fwrite (&n, 4, 1, f);
        for (float s : x) { const int16_t v = (int16_t) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767); std::fwrite (&v, 2, 1, f); }
        std::fclose (f);
    }
    Engine e;  e.prepare (44100);
    std::mutex m;  Progression got;  Overview ov;  std::atomic<int> count { 0 };
    AnalysisJob job (e, [&] (const Progression& p, const Overview& o) { const std::lock_guard<std::mutex> l (m); got = p; ov = o; ++count; e.setProgression (p); });
    job.setSampleRate (44100);
    job.analyseFile (path);
    for (int i = 0; i < 2000 && count == 0 && job.state() != AnalysisJob::State::failed; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    { const std::lock_guard<std::mutex> l (m); check (count == 1 && got.count == 4 && got.seg[1].chord == C (8, Quality::maj7) && std::abs (got.anchor) < 0.01 && ov.valid, "Lee un WAV del disco y publica la progresion", text (got) + ", inicio " + fix (got.anchor, 2)); }
    job.analyseFile (dir + "/no existe.mp3");
    for (int i = 0; i < 300 && job.state() != AnalysisJob::State::failed; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    check (job.state() == AnalysisJob::State::failed, "Un archivo que no existe se avisa, no se cae");

    // Sidechain: el proyecto va por el compas 5 y medio cuando se empieza a escuchar
    count = 0;  job.listen (true);
    for (int i = 0; i < 200 && ! e.listening; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (5));
    Settings s;  Transport t;  t.playing = t.hasBeat = true;  t.bpm = 128;
    const Vec quiet (512, 0.0f);  Vec o1 (512), o2 (512);
    const size_t start = (size_t) (18.0 * 60 / 128 * 44100);
    for (size_t p = start; p + 512 <= x.size() && count < 2; p += 512)
    {
        t.beat = (double) p / 44100 * 128 / 60;
        const float* i2[2] { quiet.data(), quiet.data() }; const float* sc[1] { x.data() + p }; float* o[2] { o1.data(), o2.data() };
        e.process (i2, 2, sc, 1, o, 2, 512, s, t);
        if ((p / 512) % 8 == 0) std::this_thread::sleep_for (std::chrono::milliseconds (3));
    }
    for (int i = 0; i < 400 && count == 0; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    job.listen (false);
    {
        const std::lock_guard<std::mutex> l (m);  int ok = 0, all = 0;
        for (double beat = 20.5; beat < 60; beat += 1) { const int k = got.at (beat - got.anchor); ++all; ok += k >= 0 && got.seg[(size_t) k].chord == b.seg[(size_t) ((int) (beat / 4) % 4)].chord; }
        check (count > 0 && got.source == 2 && ok > 0.95 * all, "Escucha el sidechain y encaja con los compases del proyecto", text (got) + ", " + fix (100.0 * ok / std::max (1, all), 0) + " % en su sitio");
    }
    {   // Mientras escucha, el usuario salta a otro punto que no cae en compás: se olvida lo anterior y vuelve a empezar
        count = 0;  job.listen (true);
        for (int i = 0; i < 200 && ! e.listening; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (5));
        size_t p = 0;  bool moved = false;
        while (p + 512 <= x.size() && ! (moved && count > 0))
        {
            if (! moved && p > 44100 * 5) { p = 44100 * 12 + 1234; moved = true; }
            t.beat = (double) p / 44100 * 128 / 60;
            const float* i2[2] { quiet.data(), quiet.data() }; const float* sc[1] { x.data() + p }; float* o[2] { o1.data(), o2.data() };
            e.process (i2, 2, sc, 1, o, 2, 512, s, t);  p += 512;
            std::this_thread::sleep_for (std::chrono::microseconds (900));
        }
        for (int i = 0; i < 300 && count == 0; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
        job.listen (false);
        const std::lock_guard<std::mutex> l (m);  int ok = 0, all = 0;
        const double from = std::round (got.anchor / 4) * 4;        // solo lo que ya pudo oír
        for (double beat = from + 0.5; beat < from + 11; beat += 1) { const int k = got.at (beat - got.anchor); ++all; ok += k >= 0 && got.seg[(size_t) k].chord == b.seg[(size_t) ((int) (beat / 4) % 4)].chord; }
        check (count > 0 && from >= 28 && ok == all, "Un salto del transporte reinicia la escucha", text (got) + ", " + fix (100.0 * ok / all, 0) + " %");
    }
    std::filesystem::remove (real);
}

void writeWav (const std::string& path, const Stereo& s, uint32_t sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");  if (! f) return;
    const uint32_t n = (uint32_t) s.l.size() * 4, bytes = sr * 4, riff = 36 + n, sz = 16;  const uint16_t one = 1, two = 2, four = 4, sixteen = 16;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f); std::fwrite (&sz, 4, 1, f); std::fwrite (&one, 2, 1, f); std::fwrite (&two, 2, 1, f); std::fwrite (&sr, 4, 1, f); std::fwrite (&bytes, 4, 1, f); std::fwrite (&four, 2, 1, f); std::fwrite (&sixteen, 2, 1, f); std::fwrite ("data", 1, 4, f); std::fwrite (&n, 4, 1, f);
    for (size_t i = 0; i < s.l.size(); ++i) for (float v : { s.l[i], s.r[i] }) { const int16_t q = (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767); std::fwrite (&q, 2, 1, f); }
    std::fclose (f);
}
} // namespace

int main (int argc, char** argv)
{
    testVoicing();  testAnalysis();  testVoice();  testSafety();  testRealtime();
    testJob (argc > 2 ? argv[2] : ".");
    if (argc > 2 && std::strcmp (argv[1], "wav") == 0)
    {
        const auto v = signals::voice (48000, 7.5, { 60, 60, 63, 62, 63, 63, 68, 67, 65, 65, 68, 67, 67, 65, 62, 59 });
        writeWav (std::string (argv[2]) + "/voz.wav", { v, v }, 48000);
        for (int m = 0; m < 3; ++m) { Engine e; e.prepare (48000); Settings s; s.mix = 1; s.mode = (Mode) m; s.voices = 3; writeWav (std::string (argv[2]) + "/robot" + std::to_string (m) + ".wav", run (e, v, s, 48000, 256), 48000); }
    }
    std::cout << (failures ? "\nFALLOS: " + std::to_string (failures) : std::string ("\nTODO CORRECTO")) << std::endl;
    return failures ? 1 : 0;
}
