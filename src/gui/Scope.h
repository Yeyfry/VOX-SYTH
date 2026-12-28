#pragma once
/*  Datos de la pantalla: onda deslizante y espectro. Todo se calcula en el hilo de interfaz con lo que dejó el hilo de audio
    en dos colas; si la ventana está cerrada, nadie las llena.                                                                  */
#include "../dsp/Engine.h"
#include "../dsp/Fft.h"
#include <complex>
#include <vector>

namespace vox
{
class Scope
{
public:
    static constexpr int columns = 900, points = 226, order = 12, size = 1 << order;
    struct Column { float inLo = 0, inHi = 0, outLo = 0, outHi = 0; };
    /** true si hay algo que se mueve. */
    bool update (Engine& e, double sampleRate)
    {
        const double window = 2.4;                                                 // segundos que caben en la pantalla
        const int per = std::max (1, (int) (sampleRate * window / columns));
        size_t gotIn = drain (e.scopeIn, histIn, pendIn), gotOut = drain (e.scopeOut, histOut, pendOut);
        size_t at = 0;
        const size_t ready = std::min (pendIn.size(), pendOut.size());
        for (; at + (size_t) per <= ready; at += (size_t) per)
        {
            Column c;
            for (size_t i = at; i < at + (size_t) per; ++i) { c.inLo = std::min (c.inLo, pendIn[i]); c.inHi = std::max (c.inHi, pendIn[i]); c.outLo = std::min (c.outLo, pendOut[i]); c.outHi = std::max (c.outHi, pendOut[i]); }
            ring[(size_t) head] = c;  head = (head + 1) % columns;
        }
        pendIn.erase (pendIn.begin(), pendIn.begin() + (std::ptrdiff_t) at);  pendOut.erase (pendOut.begin(), pendOut.begin() + (std::ptrdiff_t) at);
        if (pendIn.size() > 65536) pendIn.clear();
        if (pendOut.size() > 65536) pendOut.clear();
        if (gotIn + gotOut == 0) { ++silentTicks; } else silentTicks = 0;
        if (silentTicks < 4) { spectrum (histIn, specIn, sampleRate); spectrum (histOut, specOut, sampleRate); }
        loud = false;
        for (const auto& c : ring) loud = loud || c.inHi - c.inLo > 0.002f || c.outHi - c.outLo > 0.002f;
        return gotOut > 0 && (loud || wasLoud > 0) ? (wasLoud = loud ? 20 : wasLoud - 1, true) : false;
    }
    const Column& column (int i) const noexcept { return ring[(size_t) ((head + i) % columns)]; }          // 0 = más antigua
    bool hasSignal() const noexcept { return loud; }
    std::array<float, points> specIn = blank(), specOut = blank();                                              // dB
    static double frequency (int i) noexcept { return 20.0 * std::pow (1000.0, (double) i / (points - 1)); }
private:
    static std::array<float, points> blank() { std::array<float, points> a; a.fill (-90); return a; }
    size_t drain (SpscFifo& f, std::vector<float>& hist, std::vector<float>& pend)
    {
        std::array<float, 2048> b;  size_t total = 0;
        while (const size_t n = f.pop (b.data(), b.size()))
        {
            pend.insert (pend.end(), b.begin(), b.begin() + (std::ptrdiff_t) n);
            hist.insert (hist.end(), b.begin(), b.begin() + (std::ptrdiff_t) n);
            total += n;
        }
        if (hist.size() > (size_t) size) hist.erase (hist.begin(), hist.end() - size);
        return total;
    }
    void spectrum (const std::vector<float>& hist, std::array<float, points>& out, double sr)
    {
        if (hist.size() < (size_t) size) return;
        for (int i = 0; i < size; ++i) work[(size_t) i] = hist[(size_t) i] * (float) (0.5 - 0.5 * std::cos (6.283185307 * i / size));
        fft.transform (work.data());
        const double bin = sr / size;
        for (int p = 0; p < points; ++p)
        {
            const double a = std::max (1.0, frequency (std::max (0, p - 1)) / bin), b = std::min (size / 2 - 1.0, frequency (std::min (points - 1, p + 1)) / bin);
            float m = 0;
            if (b - a < 2) { const double c = std::clamp (frequency (p) / bin, 1.0, size / 2 - 2.0); const int k = (int) c; const float u = (float) (c - k); m = std::abs (work[(size_t) k]) * (1 - u) + std::abs (work[(size_t) k + 1]) * u; }
            else for (int k = (int) a; k <= (int) b; ++k) m = std::max (m, std::abs (work[(size_t) k]));
            // 4 dB por octava de inclinación, como los analizadores de mezcla: una voz normal se ve pareja
            const float db = 20.0f * std::log10 (m * 4.0f / size + 1e-9f) + 4.0f * (float) std::log2 (frequency (p) / 1000.0) + 18.0f;
            auto& o = out[(size_t) p];
            o += (db > o ? 0.55f : 0.16f) * (std::max (db, -90.0f) - o);
        }
    }
    Fft fft { order };
    std::vector<std::complex<float>> work = std::vector<std::complex<float>> ((size_t) size);
    std::vector<float> histIn, histOut, pendIn, pendOut;
    std::array<Column, columns> ring {};
    int head = 0, silentTicks = 100, wasLoud = 0;  bool loud = false;
};
} // namespace vox
