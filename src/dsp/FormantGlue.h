#pragma once
/*  Color y pegamento, después del vocoder:
      1) inclinación de tono (DARK - BRIGHT) y un poco de cuerpo en 220 Hz
      2) control dinámico de 2.6-5.5 kHz: quita dureza solo cuando aparece
      3) saturación tanh con antiderivada (ADAA): armónicos cálidos sin aliasing ni sobremuestreo
      4) compresor rápido estéreo enlazado (SOFT - THICK)                                                    */
#include "Realtime.h"
#include <array>

namespace vox
{
class FormantGlue
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** tone -1..1, glue 0..1 */
    void process (float* L, float* R, int n, float tone, float glue) noexcept;
    float reductionDb() const noexcept { return gainToDb (comp); }
private:
    struct Svf { float s1 = 0, s2 = 0; };
    struct Coef { float a1 = 0, a2 = 0, a3 = 0, k = 1, m0 = 1, m1 = 0, m2 = 0; };
    Coef shelf (float hz, float db, bool high) const noexcept;
    Coef bell (float hz, float db, float q) const noexcept;
    static float run (const Coef& c, Svf& s, float x) noexcept
    {
        const float v3 = x - s.s2, v1 = c.a1 * s.s1 + c.a2 * v3, v2 = s.s2 + c.a2 * s.s1 + c.a3 * v3;
        s.s1 = 2 * v1 - s.s1;  s.s2 = 2 * v2 - s.s2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
    double sr = 48000;
    float toneNow = 0, glueNow = 0;
    Coef low, high, body, harsh;
    std::array<std::array<Svf, 4>, 2> st {};
    std::array<float, 2> last {}, lastF {};
    float envelope = 0, comp = 1, harshEnv = 0, fullEnv = 0;
};
} // namespace vox
