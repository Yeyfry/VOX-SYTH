#pragma once
/*  Plugin VST3. Procesador y controlador viven en un solo componente (SingleComponentEffect): la pantalla lee el medidor, la
    onda y los acordes directamente de memoria compartida sin bloqueos, sin tener que mandarlos por mensajes del host 30 veces por
    segundo.

    Hilos:   audio      process()                 nunca reserva, bloquea ni llama al sistema
             interfaz   menús, ratón, dibujo      publica progresiones por TripleBuffer
             análisis   AnalysisJob               decodifica y analiza; entrega por adopt()                                              */
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"          // siempre el primero: renombra setState/getState del controlador
#include "../dsp/AnalysisJob.h"
#include "Params.h"

namespace vox
{
class Plugin : public Steinberg::Vst::SingleComponentEffect
{
public:
    Plugin();
    ~Plugin() override;
    static Steinberg::FUnknown* create (void*) { return static_cast<Steinberg::Vst::IAudioProcessor*> (new Plugin); }

    Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API setProcessing (Steinberg::TBool) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API setBusArrangements (Steinberg::Vst::SpeakerArrangement*, Steinberg::int32, Steinberg::Vst::SpeakerArrangement*, Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize (Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup&) override;
    Steinberg::uint32  PLUGIN_API getTailSamples() override { return (Steinberg::uint32) (0.3 * processSetup.sampleRate); }
    Steinberg::tresult PLUGIN_API process (Steinberg::Vst::ProcessData&) override;
    Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream*) override;
    Steinberg::IPlugView* PLUGIN_API createView (Steinberg::FIDString name) override;
    Steinberg::tresult performEdit (Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue) override;

    // ----- para la interfaz -----
    double normal (int id) { return getParamNormalized ((Steinberg::Vst::ParamID) id); }
    void edit (int id, double normalised);                      // begin + perform + end
    struct Harmony { Progression progression; Overview overview; uint32_t version = 0; };
    Harmony harmony() const;
    void adopt (const Progression&, const Overview&);           // desde cualquier hilo que no sea el de audio
    void adopt (const Progression&);                            // conserva la silueta del beat
    void markDirty();                                           // solo hilo de interfaz: el proyecto tiene cambios sin guardar
    Engine& engine() noexcept { return dsp; }
    AnalysisJob& job() noexcept { return *analysis; }
    double sampleRate() const noexcept { return rate.load(); }
    bool sidechainConnected() const noexcept { return sideActive.load(); }
    std::atomic<float> uiScale { 0.85f };

private:
    Engine dsp;
    ParamValues values;
    std::unique_ptr<AnalysisJob> analysis;
    mutable std::mutex harmonyLock;
    Harmony current;
    std::atomic<double> rate { 48000 };
    std::atomic<bool> sideActive { false };
    std::array<float, 64> quiet {};
};
extern const Steinberg::FUID kPluginUID;
} // namespace vox
