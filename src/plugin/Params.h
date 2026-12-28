#pragma once
/*  Lista única de parámetros: de aquí salen los del host, los de la interfaz y los del estado.
    Los números de id no se cambian nunca: son los que guardan los proyectos y la automatización.  */
#include "../dsp/Engine.h"
#include "public.sdk/source/vst/vstparameters.h"
#include <memory>

namespace vox
{
enum ParamId : int
{
    kInput = 0, kOutput, kMix, kFormant, kGlue, kMode, kVoices, kChorus, kOctave, kHarmony, kFollow, kView, kBypass,
    kParamCount
};

struct ParamSpec
{
    const char* title;  const char* units;
    double min, max, def;
    int steps;                               // 0 = continuo
    const char* const* names;                // solo los de lista
    const char* key;                         // nombre en la documentación
    double toPlain (double n) const noexcept { n = n < 0 ? 0 : n > 1 ? 1 : n; return steps > 0 ? min + (double) (int) (n * steps + 0.5) * (max - min) / steps : min + n * (max - min); }
    double toNormal (double p) const noexcept { return (p - min) / (max - min); }
};
const ParamSpec& spec (int id) noexcept;
std::string paramText (int id, double normal);                 // "62 %", "+3.0 dB", "THICK"
bool paramFromText (int id, const std::string&, double& normal);

/** Valores normalizados que lee el hilo de audio. Cada uno es atómico; el bloque toma una copia al empezar. */
struct ParamValues
{
    std::array<std::atomic<double>, kParamCount> v;
    ParamValues() { for (int i = 0; i < kParamCount; ++i) v[(size_t) i] = spec (i).toNormal (spec (i).def); }
    double plain (int id) const noexcept { return spec (id).toPlain (v[(size_t) id].load (std::memory_order_relaxed)); }
    Settings settings() const noexcept;
};
std::unique_ptr<Steinberg::Vst::Parameter> makeParameter (int id);

struct FactorySound { const char* name; double mix, formant, glue; int mode, voices; bool chorus, octave, harmony; };
const std::vector<FactorySound>& factorySounds();
} // namespace vox
