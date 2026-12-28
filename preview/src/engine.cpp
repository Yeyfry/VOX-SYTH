/*  Puente para el navegador: el mismo motor del plugin (src/dsp) compilado a WebAssembly. Un solo motor por módulo. */
#include "../../src/dsp/ChordAnalyzer.h"
#include "../../src/dsp/Engine.h"
#include <cstdlib>
#include <new>
using namespace vox;
#define API extern "C" __attribute__ ((visibility ("default"), used))
namespace
{
constexpr int kMax = 2048;
float io[4][kMax];
alignas (Engine) unsigned char room[sizeof (Engine)];
Engine* engine = nullptr;
Settings settings;  Progression next, found;  AnalysisResult result;  float grain = 1e-15f;
}
API void init (double sampleRate) { engine = new (room) Engine; engine->prepare (sampleRate); }
API float* channel (int i) { return io[i]; }
API void set (int id, double v)
{
    switch (id)
    {
        case 0: settings.inputDb = (float) v; break;        case 1: settings.outputDb = (float) v; break;
        case 2: settings.mix = (float) v * 0.01f; break;    case 3: settings.formant = (float) v * 0.01f; break;
        case 4: settings.glue = (float) v * 0.01f; break;   case 5: settings.mode = (Mode) (int) v; break;
        case 6: settings.voices = (int) v; break;           case 7: settings.chorus = v > 0.5; break;
        case 8: settings.octave = v > 0.5; break;           case 9: settings.harmony = v > 0.5; break;
        case 10: settings.follow = v > 0.5; break;          case 12: settings.bypass = v > 0.5; break;
        default: break;
    }
}
API void segment (int i, int root, int quality, double beats) { if (i >= 0 && i < kMaxSegments) next.seg[(size_t) i] = { { (int8_t) root, (Quality) quality }, (float) beats }; }
API void progression (int count, double bpm, double anchor) { next.count = count; next.bpm = (float) bpm; next.anchor = anchor; engine->setProgression (next); if (engine->manual >= count) engine->manual = 0; }
API void hold (int i) { engine->manual = i; }
API void process (int n, int playing, double beat, double bpm)
{
    // El navegador no apaga los números desnormalizados: un grano inaudible evita que el silencio cueste CPU
    if (settings.mix > 0 && ! settings.bypass) for (int i = 0; i < n; ++i) { io[0][i] += grain; io[1][i] += grain; grain = -grain; }
    const float* in[] { io[0], io[1] };  float* out[] { io[2], io[3] };
    engine->process (in, 2, nullptr, 0, out, 2, n, settings, { playing != 0, playing != 0, beat, bpm });
}
API double meter (int i)
{
    auto& t = engine->telemetry;
    switch (i)
    {
        case 0: return std::max (t.in[0].load(), t.in[1].load());   case 1: return std::max (t.out[0].load(), t.out[1].load());
        case 2: return t.segment.load();                            case 3: return t.phase.load();
        case 4: return (double) (uint32_t) t.notesLow.load();       case 5: return (double) (uint32_t) (t.notesLow.load() >> 32);
        case 6: return (double) (uint32_t) t.notesHigh.load();      default: return 0;
    }
}
API float* room_for (int samples) { return (float*) std::malloc ((size_t) samples * sizeof (float)); }
API int analyse (float* mono, int samples, double sampleRate)
{
    AnalysisInput in;  in.mono = mono;  in.length = (size_t) samples;  in.sampleRate = sampleRate;
    result = ChordAnalyzer().analyse (in);  found = result.progression;
    std::free (mono);
    return result.ok ? found.count : 0;
}
API double answer (int what, int i)
{
    switch (what)
    {
        case 0: return found.bpm;       case 1: return found.keyRoot;  case 2: return found.keyMinor;  case 3: return result.firstDownbeat;  case 4: return found.confidence;
        case 5: return found.seg[(size_t) i].chord.root;  case 6: return (int) found.seg[(size_t) i].chord.quality;  case 7: return found.seg[(size_t) i].beats;
        default: return 0;
    }
}
