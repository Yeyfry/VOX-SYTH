#include "AnalysisJob.h"
#include <chrono>
#include <cstring>
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#elif defined(_MSC_VER)
 #pragma warning (push, 0)
#endif
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DEVICE_IO
#define MA_NO_THREADING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_ENCODING
#include "../../external/miniaudio.h"
#if defined(__GNUC__) || defined(__clang__)
 #pragma GCC diagnostic pop
#elif defined(_MSC_VER)
 #pragma warning (pop)
#endif

namespace vox
{
std::vector<float> loadMono (const std::string& path, double& sampleRate, double maxSeconds)
{
    ma_decoder_config cfg = ma_decoder_config_init (ma_format_f32, 0, 0);
    ma_decoder dec;
   #if defined(_WIN32)
    std::wstring wide ((size_t) MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, nullptr, 0), L'\0');
    MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, wide.data(), (int) wide.size());
    if (ma_decoder_init_file_w (wide.c_str(), &cfg, &dec) != MA_SUCCESS) return {};
   #else
    if (ma_decoder_init_file (path.c_str(), &cfg, &dec) != MA_SUCCESS) return {};
   #endif
    std::vector<float> out, block ((size_t) 8192 * dec.outputChannels);
    sampleRate = dec.outputSampleRate;
    const size_t limit = (size_t) (maxSeconds * sampleRate);
    while (out.size() < limit)
    {
        ma_uint64 got = 0;
        const auto r = ma_decoder_read_pcm_frames (&dec, block.data(), 8192, &got);
        for (ma_uint64 i = 0; i < got; ++i)
        {
            float s = 0;
            for (ma_uint32 c = 0; c < dec.outputChannels; ++c) s += block[(size_t) (i * dec.outputChannels + c)];
            s /= (float) dec.outputChannels;
            out.push_back (std::isfinite (s) ? s : 0.0f);
        }
        if (r != MA_SUCCESS || got == 0) break;
    }
    ma_decoder_uninit (&dec);
    return out;
}

AnalysisJob::AnalysisJob (Engine& e, Callback c) : engine (e), callback (std::move (c)), worker ([this] { run(); }) {}
AnalysisJob::~AnalysisJob()
{
    { const std::lock_guard<std::mutex> l (lock); quit = true; }
    cancel = true;  stopListening = true;
    wake.notify_all();
    worker.join();
}
void AnalysisJob::analyseFile (const std::string& p)
{
    { const std::lock_guard<std::mutex> l (lock); pending = p; wantListen = false; }
    cancel = true;  stopListening = true;                 // un archivo nuevo sustituye a lo que hubiera en curso
    done = 0;  now = State::loading;
    wake.notify_all();
}
void AnalysisJob::listen (bool on)
{
    if (! on) { stopListening = true; return; }
    { const std::lock_guard<std::mutex> l (lock); pending.clear(); wantListen = true; }
    cancel = true;  heard = 0;
    wake.notify_all();
}

void AnalysisJob::run()
{
    for (;;)
    {
        std::string path;  bool live = false;
        {
            std::unique_lock<std::mutex> l (lock);
            wake.wait (l, [this] { return quit || ! pending.empty() || wantListen; });
            if (quit) return;
            path.swap (pending);  live = wantListen;  wantListen = false;
            cancel = false;  stopListening = false;
        }
        if (! path.empty()) fromFile (path); else if (live) fromSidechain();
    }
}

Overview AnalysisJob::outline (const std::vector<float>& x, double sr, const AnalysisResult& r)
{
    Overview o;
    const double len = r.progression.bpm > 0 ? r.progression.totalBeats() * 60.0 / r.progression.bpm : (double) x.size() / sr;
    const size_t a = std::min (x.size(), (size_t) (std::max (0.0, r.firstDownbeat) * sr)), n = std::min (x.size() - a, (size_t) (len * sr));
    if (n < Overview::columns) return o;
    std::array<float, Overview::columns> pk {};  float top = 1.0e-6f;
    for (size_t c = 0; c < Overview::columns; ++c)
    {
        for (size_t i = a + n * c / Overview::columns, e = a + n * (c + 1) / Overview::columns; i < e; ++i) pk[c] = std::max (pk[c], std::abs (x[i]));
        top = std::max (top, pk[c]);
    }
    for (size_t c = 0; c < Overview::columns; ++c) o.peak[c] = (uint8_t) (255.0f * pk[c] / top);
    o.valid = true;
    return o;
}

void AnalysisJob::fromFile (const std::string& path)
{
    now = State::loading;  done = 0;
    double sr = 0;
    const auto x = loadMono (path, sr);
    if (cancel) return;
    if (x.empty()) { now = State::failed; return; }
    now = State::analysing;
    AnalysisInput in;  in.mono = x.data();  in.length = x.size();  in.sampleRate = sr;  in.cancel = &cancel;  in.progress = &done;
    auto r = analyzer.analyse (in);
    if (cancel) return;
    if (! r.ok) { now = State::failed; return; }
    // Se supone que el beat empieza al principio del proyecto; si no, un clic en un acorde lo vuelve a encajar
    double anchor = r.firstDownbeat * r.progression.bpm / 60.0;
    if (std::abs (anchor - std::round (anchor)) < 0.15) anchor = std::round (anchor);
    r.progression.anchor = anchor;  r.progression.source = 1;
    callback (r.progression, outline (x, sr, r));
    now = State::idle;
}

void AnalysisJob::fromSidechain()
{
    now = State::listening;  heard = 0;
    const double sr = rate;
    std::vector<float> x, block (4096);
    while (engine.sideFifo.pop (block.data(), block.size()) > 0) {}        // tira lo viejo
    engine.captureStarted = false;  engine.captureBroken = false;  engine.listening = true;
    size_t analysed = 0;
    const size_t enough = (size_t) (45 * sr);
    while (! stopListening && x.size() < enough)
    {
        if (engine.captureBroken)
        {   // Se vacía la cola con la captura en pausa y se empieza otra vez desde la nueva posición
            engine.listening = false;
            std::this_thread::sleep_for (std::chrono::milliseconds (120));
            while (engine.sideFifo.pop (block.data(), block.size()) > 0) {}
            x.clear();  analysed = 0;  heard = 0;
            engine.captureStarted = false;  engine.captureBroken = false;  engine.listening = true;
        }
        const size_t n = engine.sideFifo.pop (block.data(), block.size());
        if (n == 0) { std::this_thread::sleep_for (std::chrono::milliseconds (15)); continue; }
        x.insert (x.end(), block.begin(), block.begin() + (std::ptrdiff_t) n);
        heard = (float) ((double) x.size() / sr);
        const bool last = x.size() >= enough;
        if (x.size() < (size_t) (8 * sr) || (! last && x.size() < analysed + (size_t) (4 * sr))) continue;
        analysed = x.size();
        AnalysisInput in;  in.mono = x.data();  in.length = x.size();  in.sampleRate = sr;  in.cancel = &cancel;
        const double beat = engine.captureBeat, bpm = engine.captureBpm;
        if (engine.capturePlaying) { in.knownBpm = bpm; in.firstBeat = std::fmod (4.0 - std::fmod (beat + 4.0e6, 4.0), 4.0) * 60.0 / bpm; }
        auto r = analyzer.analyse (in);
        if (cancel || ! r.ok) continue;
        r.progression.source = 2;
        r.progression.anchor = engine.capturePlaying ? beat + r.firstDownbeat * bpm / 60.0 : 0.0;
        callback (r.progression, outline (x, sr, r));
    }
    engine.listening = false;
    now = State::idle;
}
} // namespace vox
