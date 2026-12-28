#include "Engine.h"
#if defined(__SSE2__) || defined(_M_X64)
 #include <immintrin.h>
#endif

namespace vox
{
namespace
{
/** Apaga los números desnormalizados mientras dura el bloque: en los silencios multiplicarían el uso de CPU. */
struct NoDenormals
{
   #if defined(__SSE2__) || defined(_M_X64)
    unsigned int old = _mm_getcsr();
    NoDenormals() noexcept { _mm_setcsr (old | 0x8040); }
    ~NoDenormals() { _mm_setcsr (old); }
   #elif defined(__aarch64__)
    uint64_t old;
    NoDenormals() noexcept { __asm__ __volatile__ ("mrs %0, fpcr" : "=r" (old)); __asm__ __volatile__ ("msr fpcr, %0" : : "r" (old | (1ull << 24))); }
    ~NoDenormals() { __asm__ __volatile__ ("msr fpcr, %0" : : "r" (old)); }
   #endif
};
}

Engine::Engine() : progression (defaultProgression())
{
    sideFifo.resize (1 << 19);  scopeIn.resize (1 << 14);  scopeOut.resize (1 << 14);
    prepare (48000);
}

void Engine::prepare (double r) noexcept
{
    sr = r;
    pitch.prepare (r);  carrier.prepare (r);  vocoder.prepare (r);  glue.prepare (r);
    inGain.prepare (r, 0.02, 1);  outGain.prepare (r, 0.02, 1);  wet.prepare (r, 0.02, 0);  dry.prepare (r, 0.02, 1);  active.prepare (r, 0.015, 1);
    reset();
}
void Engine::reset() noexcept
{
    pitch.reset();  carrier.reset();  vocoder.reset();  glue.reset();
    modPower = wetPower = 0;  levelNow = 1;  lead = -1;  gate = 0;  chordNow = {};  idle = fresh = true;
    for (auto* s : { &inGain, &outGain, &wet, &dry, &active }) s->jump();
}

void Engine::noteOn (int p) noexcept
{
    for (int i = 0; i < heldCount; ++i) if (held[(size_t) i] == p) return;
    if (heldCount < (int) held.size()) { int i = heldCount++; while (i > 0 && held[(size_t) i - 1] > p) { held[(size_t) i] = held[(size_t) i - 1]; --i; } held[(size_t) i] = p; }
}
void Engine::noteOff (int p) noexcept
{
    for (int i = 0; i < heldCount; ++i) if (held[(size_t) i] == p) { for (int j = i; j + 1 < heldCount; ++j) held[(size_t) j] = held[(size_t) j + 1]; --heldCount; return; }
}

void Engine::chooseNotes (const Settings& s) noexcept
{
    if (noteCount == 0) return;
    // La nota del acorde más cercana a la voz, en cualquier octava. La histéresis evita que salte entre dos.
    if (s.follow && pitch.voiced())
    {
        const float sung = pitch.note();
        float best = 1.0e9f, pick = lead;
        for (int i = 0; i < noteCount; ++i)
        {
            const float pc = (float) (notes[(size_t) i] % 12), n = pc + 12.0f * std::round ((sung - pc) / 12.0f);
            const float c = std::abs (sung - n) - (n == lead ? 0.6f : 0.0f);
            if (c < best) { best = c; pick = n; }
        }
        lead = std::clamp (pick, 33.0f, 81.0f);
    }
    else if (lead < 0 || ! s.follow) lead = (float) notes[0] + 12.0f;
    else
    {   // sin altura clara: conserva la nota, pero que pertenezca al acorde actual
        float best = 1.0e9f, pick = lead;
        for (int i = 0; i < noteCount; ++i) { const float pc = (float) (notes[(size_t) i] % 12), n = pc + 12.0f * std::round ((lead - pc) / 12.0f); if (const float c = std::abs (lead - n); c < best) { best = c; pick = n; } }
        lead = pick;
    }
    carrier.setNotes (notes.data(), noteCount, lead);
}

void Engine::process (const float* const* in, int inCh, const float* const* side, int sideCh, float* const* out, int outCh, int total, const Settings& s, const Transport& t) noexcept
{
    const NoDenormals noDenormals;
    progression.update();
    const auto& p = progression.read();
    peakIn = peakOut = {};

    if (sideCh > 0 && side != nullptr && listening.load (std::memory_order_relaxed))
    {
        if (! captureStarted.load (std::memory_order_relaxed))
        {
            captureBeat = t.beat;  captureBpm = t.bpm;  capturePlaying = t.playing && t.hasBeat && t.bpm > 0;
            captureStarted.store (true, std::memory_order_release);
        }
        else
        {   // Volver al inicio de un bucle de compases enteros no molesta; cualquier otro salto, sí
            const bool rolling = t.playing && t.hasBeat && t.bpm > 0;
            const double jump = t.beat - sideExpected, bars = jump / 4;
            if (rolling != capturePlaying.load (std::memory_order_relaxed) || (rolling && std::abs (jump) > 0.05 && std::abs (bars - std::round (bars)) > 0.0125)) captureBroken = true;
        }
        sideExpected = t.beat + total * t.bpm / 60.0 / sr;
        for (int i = 0; i < total; i += kChunk)
        {
            const int n = std::min (kChunk, total - i);
            for (int k = 0; k < n; ++k) tap[(size_t) k] = sideCh > 1 ? 0.5f * (side[0][i + k] + side[1][i + k]) : side[0][i + k];
            if (! sideFifo.push (tap.data(), (size_t) n)) captureBroken = true;
        }
    }
    if (sideCh > 0 && side != nullptr) { float m = 0; for (int i = 0; i < total; i += 4) m = std::max (m, std::abs (side[0][i])); telemetry.sidechain.store (m > 1.0e-4f, std::memory_order_relaxed); }
    else telemetry.sidechain.store (false, std::memory_order_relaxed);

    // Qué acorde suena. El host manda si está en marcha; si no, el que se eligió en pantalla.
    int segment = p.count > 0 ? std::clamp (manual.load (std::memory_order_relaxed), 0, p.count - 1) : -1;  float phase = 0;
    const double bpm = t.bpm > 0 ? t.bpm : p.bpm > 0 ? p.bpm : 120.0;
    double scale = 1;
    if (t.bpm > 0 && p.bpm > 0) scale = std::exp2 (-std::round (std::log2 (t.bpm / p.bpm)));     // análisis a la mitad o al doble del proyecto
    const double beatsPerSample = bpm / 60.0 / sr;

    for (int at = 0; at < total; at += kChunk)
    {
        const int n = std::min (kChunk, total - at);
        if (t.playing && t.hasBeat) segment = p.at ((t.beat + at * beatsPerSample - p.anchor) * scale, &phase);
        if (heldCount > 0) { noteCount = std::min (4, heldCount); for (int i = 0; i < noteCount; ++i) notes[(size_t) i] = held[(size_t) i]; chordNow = {}; }
        else if (segment >= 0) { const auto c = p.seg[(size_t) segment].chord; if (! (c == chordNow) || chordNow.quality == Quality::none) { noteCount = voicing (c, notes); chordNow = c; } }
        const float* i2[2] { in[0] + at, (inCh > 1 ? in[1] : in[0]) + at };
        float* o2[2] { out[0] + at, (outCh > 1 ? out[1] : out[0]) + at };
        chunk (i2, inCh, o2, outCh, n, s);
    }

    uint64_t lo = 0, hi = 0;
    for (int k = 0; k < VoiceEngine::kSlots; ++k)
        if (carrier.slotLevel (k) > 0.05f && ! idle) { const int m = std::clamp ((int) std::lround (carrier.slotNote (k)), 0, 127); (m < 64 ? lo : hi) |= 1ull << (m & 63); }
    constexpr auto relaxed = std::memory_order_relaxed;
    telemetry.notesLow.store (lo, relaxed);  telemetry.notesHigh.store (hi, relaxed);
    telemetry.segment.store (std::max (0, segment), relaxed);  telemetry.phase.store (phase, relaxed);
    telemetry.playing.store (t.playing, relaxed);  telemetry.midi.store (heldCount > 0, relaxed);  telemetry.bpm.store ((float) t.bpm, relaxed);
    telemetry.beat.store (t.beat, relaxed);
    telemetry.reduction.store (glue.reductionDb(), relaxed);
    for (size_t c = 0; c < 2; ++c) { telemetry.in[c].store (peakIn[c], relaxed); telemetry.out[c].store (peakOut[c], relaxed); }
}

void Engine::chunk (const float* const* in, int, float* const* out, int outCh, int n, const Settings& s) noexcept
{
    inGain.to (dbToGain (s.inputDb));  outGain.to (dbToGain (s.outputDb));  active.to (s.bypass ? 0.0f : 1.0f);
    // Mezcla de potencia constante: voz y robot no son la misma señal, así el volumen no cae a la mitad del recorrido
    const float m = std::clamp (s.mix, 0.0f, 1.0f);
    wet.to (m <= 0 ? 0.0f : std::sin (m * 1.5707963f));  dry.to (m >= 1 ? 0.0f : std::cos (m * 1.5707963f));
    if (fresh) { fresh = false; for (auto* v : { &inGain, &outGain, &wet, &dry, &active }) v->jump(); }     // la primera vez no hay nada que suavizar

    for (int i = 0; i < n; ++i) { d[0][(size_t) i] = in[0][i]; d[1][(size_t) i] = in[1][i]; }
    for (int i = 0; i < n; ++i)
    {
        const float g = inGain.next();
        x[0][(size_t) i] = d[0][(size_t) i] * g;  x[1][(size_t) i] = d[1][(size_t) i] * g;
        mono[(size_t) i] = 0.5f * (x[0][(size_t) i] + x[1][(size_t) i]);
        for (size_t c = 0; c < 2; ++c) peakIn[c] = std::max (peakIn[c], std::abs (x[c][(size_t) i]));
    }
    const bool scope = scopeOn.load (std::memory_order_relaxed);
    if (scope) scopeIn.push (mono.data(), (size_t) n);

    float e = 0;  for (int i = 0; i < n; ++i) e += mono[(size_t) i] * mono[(size_t) i];
    e /= (float) n;
    const bool robot = ! wet.still (0.0f) && ! active.still (0.0f);
    if (robot)
    {
        if (idle) { carrier.reset(); vocoder.reset(); glue.reset(); idle = false; levelNow = 1; modPower = wetPower = 0; }
        pitch.push (mono.data(), n);
        chooseNotes (s);
        CarrierSettings cs;  cs.mode = s.mode;  cs.voices = std::clamp (s.voices, 1, 4);  cs.octave = s.octave;  cs.harmony = s.harmony;  cs.chorus = s.chorus;  cs.amount = s.glue;
        carrier.render (w[0].data(), w[1].data(), n, cs);
        vocoder.process (mono.data(), w[0].data(), w[1].data(), n, s.mode, s.formant * 0.42f);
        glue.process (w[0].data(), w[1].data(), n, s.formant, s.glue);

        // El robot suena siempre igual de fuerte que la voz, sin importar modo, voces o acorde
        float ew = 0;  for (int i = 0; i < n; ++i) ew += w[0][(size_t) i] * w[0][(size_t) i] + w[1][(size_t) i] * w[1][(size_t) i];
        ew *= 0.5f / (float) n;
        const float k = 1.0f - std::exp (-(float) n / (0.30f * (float) sr));
        if (e > 1.0e-6f) { modPower += k * (e - modPower); wetPower += k * (ew - wetPower); }
        const float want = wetPower > 1.0e-9f ? std::clamp (1.12f * std::sqrt (modPower / wetPower), 0.12f, 5.0f) : 1.0f;
        const float next = levelNow + (1.0f - std::exp (-(float) n / (0.06f * (float) sr))) * (want - levelNow), inc = (next - levelNow) / (float) n;
        for (int i = 0; i < n; ++i) { levelNow += inc; w[0][(size_t) i] *= levelNow; w[1][(size_t) i] *= levelNow; }
    }
    else { idle = true; }

    const bool stereo = outCh > 1;
    for (int i = 0; i < n; ++i)
    {
        const float a = wet.next(), b = dry.next(), g = outGain.next(), on = active.next();
        float l = b * x[0][(size_t) i], r = b * x[1][(size_t) i];
        if (robot) { l += a * w[0][(size_t) i]; r += a * w[1][(size_t) i]; }
        l = on * g * l + (1 - on) * d[0][(size_t) i];  r = on * g * r + (1 - on) * d[1][(size_t) i];
        if (! stereo) l = 0.5f * (l + r);
        out[0][i] = l;  if (stereo) out[1][i] = r;
        peakOut[0] = std::max (peakOut[0], std::abs (l));  peakOut[1] = std::max (peakOut[1], std::abs (stereo ? r : l));
        tap[(size_t) i] = stereo ? 0.5f * (l + r) : l;
    }
    if (scope) scopeOut.push (tap.data(), (size_t) n);
}
} // namespace vox
