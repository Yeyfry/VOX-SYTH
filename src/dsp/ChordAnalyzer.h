#pragma once
/*  Análisis armónico y rítmico. Trabaja fuera del hilo de audio y usa memoria con libertad.

    audio mono 22.05 kHz
      ├─ flujo espectral ─► autocorrelación con peine ─► BPM ─► fase de los pulsos ─► compás
      └─ STFT 8192 ─► picos ─► afinación ─► chroma + chroma de bajo, por pulso
                                  └─ plantillas (mayor, menor, 7, maj7, m7) + Viterbi ─► acordes ─► bucle más corto que explica el tema
                                                                                         └─ perfiles de tonalidad ─► KEY            */
#include "Chords.h"
#include <atomic>
#include <vector>

namespace vox
{
struct AnalysisInput
{
    const float* mono = nullptr;
    size_t length = 0;
    double sampleRate = 44100;
    double knownBpm = 0;                     // > 0: tempo del host (sidechain); no se estima
    double firstBeat = 0;                    // con knownBpm: segundos hasta el primer inicio de compás del host
    std::atomic<bool>* cancel = nullptr;
    std::atomic<float>* progress = nullptr;  // 0..1
};
struct AnalysisResult
{
    bool ok = false;
    Progression progression;
    double firstDownbeat = 0;                // segundos
    std::vector<Chord> perBeat;
    std::array<float, 12> chroma {};
};

class ChordAnalyzer
{
public:
    static constexpr double rate = 22050.0;
    static constexpr double minBpm = 70, maxBpm = 180;
    AnalysisResult analyse (const AnalysisInput&) const;

    // Etapas sueltas, para las pruebas
    static Chord matchTemplate (const std::array<float, 12>& chroma, const std::array<float, 12>& bass, float* score = nullptr) noexcept;
    static void  estimateKey (const std::array<float, 12>& chroma, int& root, bool& minor) noexcept;
};
} // namespace vox
