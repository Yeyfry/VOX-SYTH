#pragma once
/*  Hilo de análisis: lee un archivo (WAV, MP3, FLAC) o escucha el sidechain, y avisa cuando tiene acordes nuevos.
    El hilo de audio solo escribe en una cola; aquí se puede reservar memoria y tardar lo que haga falta.            */
#include "ChordAnalyzer.h"
#include "Engine.h"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace vox
{
/** Silueta del beat analizado, para dibujarla (0-255 por columna). */
struct Overview
{
    static constexpr int columns = 450;
    std::array<uint8_t, columns> peak {};
    bool valid = false;
};

/** Decodifica a mono. Devuelve vacío si el archivo no sirve. */
std::vector<float> loadMono (const std::string& utf8Path, double& sampleRate, double maxSeconds = 360);

class AnalysisJob
{
public:
    enum class State : int { idle, loading, analysing, listening, failed };
    using Callback = std::function<void (const Progression&, const Overview&)>;        // se llama desde el hilo de análisis

    AnalysisJob (Engine&, Callback);
    ~AnalysisJob();
    void analyseFile (const std::string& utf8Path);
    void listen (bool on);
    void setSampleRate (double r) noexcept { rate = r; }
    State state() const noexcept    { return now.load(); }
    float progress() const noexcept { return done.load(); }
    float heardSeconds() const noexcept { return heard.load(); }

private:
    void run();
    void fromFile (const std::string&);
    void fromSidechain();
    static Overview outline (const std::vector<float>&, double sampleRate, const AnalysisResult&);

    Engine& engine;
    Callback callback;
    ChordAnalyzer analyzer;
    std::mutex lock;
    std::condition_variable wake;
    std::string pending;  bool wantListen = false, quit = false;
    std::atomic<bool> cancel { false }, stopListening { false };
    std::atomic<State> now { State::idle };
    std::atomic<float> done { 0 }, heard { 0 };
    std::atomic<double> rate { 48000 };
    std::thread worker;
};
} // namespace vox
