#pragma once
#include <cmath>
#include <complex>
#include <vector>

namespace vox
{
/** FFT radix-2 en el sitio. Las tablas se calculan en el constructor; transform() no reserva memoria. */
class Fft
{
public:
    explicit Fft (int order) : n (1 << order), twiddle ((size_t) n / 2), reversed ((size_t) n)
    {
        for (int i = 0; i < n / 2; ++i) twiddle[(size_t) i] = std::polar (1.0f, -6.283185307f * (float) i / (float) n);
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < order; ++b) r |= ((i >> b) & 1) << (order - 1 - b); reversed[(size_t) i] = r; }
    }
    int size() const noexcept { return n; }
    void transform (std::complex<float>* a) const noexcept
    {
        for (int i = 0; i < n; ++i) if (const int r = reversed[(size_t) i]; i < r) std::swap (a[i], a[r]);
        for (int len = 2; len <= n; len <<= 1)
            for (int i = 0, half = len / 2, step = n / len; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = twiddle[(size_t) (k * step)], x = a[i + k + half];
                    const std::complex<float> v (x.real() * w.real() - x.imag() * w.imag(), x.real() * w.imag() + x.imag() * w.real()), u = a[i + k];
                    a[i + k] = u + v;  a[i + k + half] = u - v;
                }
    }
private:
    int n;
    std::vector<std::complex<float>> twiddle;
    std::vector<int> reversed;
};
} // namespace vox
