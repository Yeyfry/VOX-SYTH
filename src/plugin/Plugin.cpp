#include "Plugin.h"
#include "../gui/Editor.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/vst/vstaudioprocessoralgo.h"
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace vox
{
const FUID kPluginUID (0x7B1E4C52, 0x90AD4F6B, 0xA3D8562E, 0x5C1F7E94);
namespace { constexpr int32 kMagic = 0x53584F56, kStateVersion = 1; }      // "VOXS"

Plugin::Plugin()
{
    current.progression = defaultProgression();
    analysis = std::make_unique<AnalysisJob> (dsp, [this] (const Progression& p, const Overview& o) { adopt (p, o); });
    processContextRequirements.needTempo().needProjectTimeMusic().needTransportState();
}
Plugin::~Plugin() = default;

tresult PLUGIN_API Plugin::initialize (FUnknown* context)
{
    if (const auto r = SingleComponentEffect::initialize (context); r != kResultOk) return r;
    addAudioInput  (STR16 ("Voice"), SpeakerArr::kStereo);
    addAudioInput  (STR16 ("Beat (Sidechain)"), SpeakerArr::kStereo, kAux, 0);
    addAudioOutput (STR16 ("Robot"), SpeakerArr::kStereo);
    addEventInput  (STR16 ("Chords (MIDI)"), 16);
    for (int i = 0; i < kParamCount; ++i) parameters.addParameter (makeParameter (i).release());
    return kResultOk;
}
tresult PLUGIN_API Plugin::terminate()
{
    dsp.scopeOn = false;
    return SingleComponentEffect::terminate();
}

tresult PLUGIN_API Plugin::setBusArrangements (SpeakerArrangement* in, int32 numIns, SpeakerArrangement* out, int32 numOuts)
{
    // Principal mono o estéreo (mono -> estéreo también); el sidechain como venga
    auto fits = [] (SpeakerArrangement a) { return a == SpeakerArr::kMono || a == SpeakerArr::kStereo; };
    if (numIns < 1 || numIns > 2 || numOuts != 1 || ! fits (in[0]) || ! fits (out[0]) || (numIns > 1 && ! fits (in[1]))) return kResultFalse;
    if (out[0] == SpeakerArr::kMono && in[0] == SpeakerArr::kStereo) return kResultFalse;
    if (auto* b = FCast<AudioBus> (audioInputs.at (0))) b->setArrangement (in[0]);
    if (numIns > 1) if (auto* b = FCast<AudioBus> (audioInputs.at (1))) b->setArrangement (in[1]);
    if (auto* b = FCast<AudioBus> (audioOutputs.at (0))) b->setArrangement (out[0]);
    return kResultTrue;
}
tresult PLUGIN_API Plugin::canProcessSampleSize (int32 s) { return s == kSample32 ? kResultTrue : kResultFalse; }
tresult PLUGIN_API Plugin::setupProcessing (ProcessSetup& s)
{
    rate = s.sampleRate;  analysis->setSampleRate (s.sampleRate);
    return SingleComponentEffect::setupProcessing (s);
}
tresult PLUGIN_API Plugin::setActive (TBool on)
{
    if (on) { dsp.prepare (rate); dsp.allNotesOff(); }
    return SingleComponentEffect::setActive (on);
}

tresult PLUGIN_API Plugin::process (ProcessData& d)
{
    if (auto* changes = d.inputParameterChanges)
        for (int32 i = 0, n = changes->getParameterCount(); i < n; ++i)
            if (auto* q = changes->getParameterData (i))
            {
                ParamValue v;  int32 offset;
                const auto id = q->getParameterId();
                if (id < kParamCount && q->getPointCount() > 0 && q->getPoint (q->getPointCount() - 1, offset, v) == kResultTrue) values.v[id].store (v, std::memory_order_relaxed);
            }
    if (auto* events = d.inputEvents)
        for (int32 i = 0, n = events->getEventCount(); i < n; ++i)
        {
            Event e {};
            if (events->getEvent (i, e) != kResultOk) continue;
            if (e.type == Event::kNoteOnEvent && e.noteOn.velocity > 0) dsp.noteOn (e.noteOn.pitch);
            else if (e.type == Event::kNoteOnEvent) dsp.noteOff (e.noteOn.pitch);
            else if (e.type == Event::kNoteOffEvent) dsp.noteOff (e.noteOff.pitch);
        }
    if (d.numSamples <= 0 || d.numOutputs < 1 || d.outputs[0].numChannels < 1 || d.outputs[0].channelBuffers32 == nullptr || d.symbolicSampleSize != kSample32) return kResultOk;

    auto& out = d.outputs[0];
    const bool hasIn = d.numInputs > 0 && d.inputs[0].numChannels > 0 && d.inputs[0].channelBuffers32 != nullptr && d.inputs[0].channelBuffers32[0] != nullptr;
    if (! hasIn || out.channelBuffers32[0] == nullptr)
    {
        for (int32 c = 0; c < out.numChannels; ++c) if (out.channelBuffers32[c]) std::memset (out.channelBuffers32[c], 0, sizeof (float) * (size_t) d.numSamples);
        out.silenceFlags = out.numChannels >= 64 ? ~0ull : (1ull << out.numChannels) - 1;
        return kResultOk;
    }
    const auto& in = d.inputs[0];
    const bool side = d.numInputs > 1 && d.inputs[1].numChannels > 0 && d.inputs[1].channelBuffers32 != nullptr && d.inputs[1].channelBuffers32[0] != nullptr;
    sideActive.store (side, std::memory_order_relaxed);

    Transport t;
    if (const auto* c = d.processContext)
    {
        t.playing = (c->state & ProcessContext::kPlaying) != 0;
        t.hasBeat = (c->state & ProcessContext::kProjectTimeMusicValid) != 0;
        t.beat = c->projectTimeMusic;
        t.bpm = (c->state & ProcessContext::kTempoValid) != 0 ? c->tempo : 0;
    }
    const int inCh = std::min<int> (2, in.numChannels), outCh = std::min<int> (2, out.numChannels);
    dsp.process (in.channelBuffers32, inCh, side ? d.inputs[1].channelBuffers32 : nullptr, side ? std::min<int> (2, d.inputs[1].numChannels) : 0, out.channelBuffers32, outCh, d.numSamples, values.settings(), t);
    out.silenceFlags = 0;
    return kResultOk;
}

//============================================================================== Estado
tresult PLUGIN_API Plugin::getState (IBStream* s)
{
    if (s == nullptr) return kInvalidArgument;
    IBStreamer w (s, kLittleEndian);
    const auto h = harmony();
    const auto& p = h.progression;
    w.writeInt32 (kMagic);  w.writeInt32 (kStateVersion);
    w.writeInt32 (kParamCount);
    for (int i = 0; i < kParamCount; ++i) { w.writeInt32 (i); w.writeDouble (values.v[(size_t) i].load()); }
    w.writeFloat (uiScale.load());
    w.writeInt32 (dsp.manual.load());
    w.writeInt32 (p.count);  w.writeInt32 (p.keyRoot);  w.writeInt32 (p.keyMinor ? 1 : 0);  w.writeInt32 (p.source);
    w.writeFloat (p.bpm);  w.writeFloat (p.confidence);  w.writeDouble (p.anchor);
    for (int i = 0; i < p.count; ++i) { w.writeInt32 (p.seg[(size_t) i].chord.root); w.writeInt32 ((int32) p.seg[(size_t) i].chord.quality); w.writeFloat (p.seg[(size_t) i].beats); }
    w.writeInt32 (h.overview.valid ? Overview::columns : 0);
    if (h.overview.valid) w.writeRaw (h.overview.peak.data(), Overview::columns);
    return kResultOk;
}
tresult PLUGIN_API Plugin::setState (IBStream* s)
{
    if (s == nullptr) return kInvalidArgument;
    IBStreamer r (s, kLittleEndian);
    // Todo se lee y se comprueba antes de tocar nada: un estado dañado no deja el plugin a medias
    int32 magic = 0, version = 0, count = 0;
    if (! r.readInt32 (magic) || magic != kMagic || ! r.readInt32 (version) || version < 1 || ! r.readInt32 (count) || count < 0 || count > 4096) return kResultFalse;
    std::array<double, kParamCount> v;
    for (int i = 0; i < kParamCount; ++i) v[(size_t) i] = spec (i).toNormal (spec (i).def);
    for (int i = 0; i < count; ++i)
    {
        int32 id = 0;  double x = 0;
        if (! r.readInt32 (id) || ! r.readDouble (x)) return kResultFalse;
        if (id >= 0 && id < kParamCount && std::isfinite (x)) v[(size_t) id] = std::clamp (x, 0.0, 1.0);
    }
    float scale = 0.85f, bpm = 0, conf = 0;  int32 manual = 0, n = 0, root = 0, minor = 0, source = 0, columns = 0;  double anchor = 0;
    Progression p;  Overview o;
    bool ok = r.readFloat (scale) && r.readInt32 (manual) && r.readInt32 (n) && r.readInt32 (root) && r.readInt32 (minor) && r.readInt32 (source) && r.readFloat (bpm) && r.readFloat (conf) && r.readDouble (anchor)
              && n >= 1 && n <= kMaxSegments && root >= 0 && root < 12 && std::isfinite (scale) && std::isfinite (bpm) && std::isfinite (conf) && std::isfinite (anchor);
    for (int i = 0; ok && i < n; ++i)
    {
        int32 cr = 0, q = 0;  float beats = 0;
        ok = r.readInt32 (cr) && r.readInt32 (q) && r.readFloat (beats) && cr >= 0 && cr < 12 && q >= 0 && q < kQualities && std::isfinite (beats) && beats > 0 && beats <= 256;
        if (ok) p.seg[(size_t) i] = { { (int8_t) cr, (Quality) q }, beats };
    }
    if (! ok) return kResultFalse;
    if (r.readInt32 (columns) && columns == Overview::columns) o.valid = r.readRaw (o.peak.data(), Overview::columns) == Overview::columns;
    p.count = n;  p.keyRoot = (int8_t) root;  p.keyMinor = minor != 0;  p.source = (uint8_t) std::clamp (source, 0, 2);
    p.bpm = std::clamp (bpm, 0.0f, 999.0f);  p.confidence = std::clamp (conf, 0.0f, 1.0f);  p.anchor = anchor;

    for (int i = 0; i < kParamCount; ++i) { values.v[(size_t) i] = v[(size_t) i]; setParamNormalized ((ParamID) i, v[(size_t) i]); }
    uiScale = std::clamp (scale, 0.5f, 2.0f);
    dsp.manual = std::clamp (manual, 0, n - 1);
    adopt (p, o);
    return kResultOk;
}

//============================================================================== Interfaz
tresult Plugin::performEdit (ParamID id, ParamValue v)
{
    // Se aplica ya: muchos hosts no llaman a process() con el transporte parado
    if (id < kParamCount) values.v[id].store (v, std::memory_order_relaxed);
    return SingleComponentEffect::performEdit (id, v);
}
void Plugin::edit (int id, double n)
{
    beginEdit ((ParamID) id);  setParamNormalized ((ParamID) id, n);  performEdit ((ParamID) id, n);  endEdit ((ParamID) id);
}
Plugin::Harmony Plugin::harmony() const { const std::lock_guard<std::mutex> l (harmonyLock); return current; }
void Plugin::adopt (const Progression& p, const Overview& o)
{
    const std::lock_guard<std::mutex> l (harmonyLock);          // aquí nunca entra el hilo de audio
    current.progression = p;  current.overview = o;  ++current.version;
    if (dsp.manual >= p.count) dsp.manual = 0;
    dsp.setProgression (p);
}
void Plugin::adopt (const Progression& p) { adopt (p, harmony().overview); }
void Plugin::markDirty() { if (componentHandler2) componentHandler2->setDirty (true); }

IPlugView* PLUGIN_API Plugin::createView (FIDString name)
{
    return name != nullptr && std::strcmp (name, ViewType::kEditor) == 0 ? new Editor (*this) : nullptr;
}
} // namespace vox
