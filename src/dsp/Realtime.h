#pragma once
/*  Piezas sin bloqueos para hablar entre hilos. Ninguna reserva memoria ni espera.
      TripleBuffer  un escritor publica un dato completo, un lector toma siempre el último (progresión de acordes)
      SpscFifo      cola de muestras de un escritor y un lector (sidechain -> análisis)
      Smoothed      rampa lineal por muestra para que ningún parámetro haga clic                                    */
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vox
{
template <typename T> class TripleBuffer
{
public:
    explicit TripleBuffer (const T& initial = {}) { for (auto& s : slots) s = initial; }
    /** Hilo escritor. */
    void publish (const T& v) noexcept
    {
        slots[back] = v;
        back = middle.exchange (back | fresh, std::memory_order_acq_rel) & 3u;
    }
    /** Hilo lector: true si había algo nuevo. */
    bool update() noexcept
    {
        if ((middle.load (std::memory_order_relaxed) & fresh) == 0) return false;
        front = middle.exchange (front, std::memory_order_acq_rel) & 3u;
        return true;
    }
    const T& read() const noexcept { return slots[front]; }
private:
    static constexpr uint32_t fresh = 4u;
    std::array<T, 3> slots {};
    uint32_t back = 0, front = 2;
    std::atomic<uint32_t> middle { 1u };
};

class SpscFifo
{
public:
    void resize (size_t powerOfTwo) { buffer.assign (powerOfTwo, 0.0f); mask = powerOfTwo - 1; head = tail = 0; }
    /** Si no cabe, descarta el bloque: el hilo de audio nunca espera. */
    bool push (const float* d, size_t n) noexcept
    {
        const auto h = head.load (std::memory_order_relaxed);
        if (buffer.size() - (h - tail.load (std::memory_order_acquire)) < n) return false;
        for (size_t i = 0; i < n; ++i) buffer[(h + i) & mask] = d[i];
        head.store (h + n, std::memory_order_release);
        return true;
    }
    size_t pop (float* d, size_t max) noexcept
    {
        const auto t = tail.load (std::memory_order_relaxed);
        const auto n = std::min (max, head.load (std::memory_order_acquire) - t);
        for (size_t i = 0; i < n; ++i) d[i] = buffer[(t + i) & mask];
        tail.store (t + n, std::memory_order_release);
        return n;
    }
private:
    std::vector<float> buffer;
    size_t mask = 0;
    std::atomic<size_t> head { 0 }, tail { 0 };
};

struct Smoothed
{
    float now = 0, target = 0, step = 0;
    int left = 0, length = 1;
    void prepare (double sampleRate, double seconds, float v) noexcept { length = std::max (1, (int) (sampleRate * seconds)); now = target = v; left = 0; }
    void to (float v) noexcept { if (v == target) return; target = v; left = length; step = (v - now) / (float) length; }
    float next() noexcept { if (left > 0) { now = --left == 0 ? target : now + step; } return now; }
    void jump() noexcept { now = target; left = 0; }
    bool still (float v) const noexcept { return left == 0 && now == v; }
};

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float onePole (double sampleRate, double seconds) noexcept { return 1.0f - (float) std::exp (-1.0 / (sampleRate * std::max (seconds, 1.0e-5))); }
} // namespace vox
