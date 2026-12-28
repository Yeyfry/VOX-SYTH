#include "Params.h"
#include "pluginterfaces/base/ustring.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vox
{
namespace
{
const char* const modes[] { "TALK", "GLASS", "THICK" };
const char* const onOff[] { "Off", "On" };
const char* const views[] { "A", "B" };
const char* const counts[] { "1", "2", "3", "4" };
const ParamSpec specs[kParamCount] {
    { "Input",           "dB", -24,  24,   0, 0, nullptr, "input" },
    { "Output",          "dB", -24,  24,   0, 0, nullptr, "output" },
    { "Robot / Mix",     "%",    0, 100,  75, 0, nullptr, "mix" },
    { "Formant / Tone",  "",  -100, 100,   0, 0, nullptr, "formant" },
    { "Harmony / Glue",  "%",    0, 100,  45, 0, nullptr, "glue" },
    { "Mode",            "",     0,   2,   2, 2, modes,   "mode" },
    { "Voices",          "",     1,   4,   2, 3, counts,  "voices" },
    { "Chorus",          "",     0,   1,   1, 1, onOff,   "chorus" },
    { "+Octave",         "",     0,   1,   0, 1, onOff,   "octave" },
    { "+Harmony",        "",     0,   1,   1, 1, onOff,   "harmony" },
    { "Follow Voice",    "",     0,   1,   1, 1, onOff,   "follow" },
    { "View A/B",        "",     0,   1,   0, 1, views,   "view" },
    { "Bypass",          "",     0,   1,   0, 1, onOff,   "bypass" } };

class PanelParameter : public Steinberg::Vst::Parameter
{
public:
    explicit PanelParameter (int i) : id (i)
    {
        using namespace Steinberg::Vst;
        const auto& s = spec (i);
        Steinberg::UString (info.title, 128).fromAscii (s.title);
        Steinberg::UString (info.shortTitle, 128).fromAscii (s.title);
        Steinberg::UString (info.units, 128).fromAscii (s.units);
        info.id = (ParamID) i;  info.stepCount = s.steps;  info.unitId = kRootUnitId;
        info.defaultNormalizedValue = s.toNormal (s.def);
        // La vista no es automatizable: cambiarla no cambia el sonido
        info.flags = i == kView ? (int) ParameterInfo::kNoFlags : (int) ParameterInfo::kCanAutomate;
        if (i == kBypass) info.flags |= ParameterInfo::kIsBypass;
        if (s.steps > 1) info.flags |= ParameterInfo::kIsList;
        setNormalized (info.defaultNormalizedValue);
    }
    void toString (Steinberg::Vst::ParamValue n, Steinberg::Vst::String128 out) const override { Steinberg::UString (out, 128).fromAscii (paramText (id, n).c_str()); }
    bool fromString (const Steinberg::Vst::TChar* text, Steinberg::Vst::ParamValue& n) const override
    {
        char a[128] {};
        Steinberg::UString (const_cast<Steinberg::Vst::TChar*> (text), 128).toAscii (a, 127);
        return paramFromText (id, a, n);
    }
    Steinberg::Vst::ParamValue toPlain (Steinberg::Vst::ParamValue n) const override { return spec (id).toPlain (n); }
    Steinberg::Vst::ParamValue toNormalized (Steinberg::Vst::ParamValue p) const override { return spec (id).toNormal (p); }
private:
    int id;
};
} // namespace

const ParamSpec& spec (int id) noexcept { return specs[id]; }

std::string paramText (int id, double n)
{
    const auto& s = spec (id);
    const double p = s.toPlain (n);
    if (s.names != nullptr) return s.names[(int) (p - s.min + 0.5)];
    char b[32];
    if (std::strcmp (s.units, "dB") == 0) std::snprintf (b, sizeof b, "%+.1f dB", std::abs (p) < 0.05 ? 0.0 : p);
    else if (id == kFormant) { if (std::abs (p) < 0.5) return "0"; std::snprintf (b, sizeof b, "%s %d", p < 0 ? "DARK" : "BRIGHT", (int) (std::abs (p) + 0.5)); }
    else std::snprintf (b, sizeof b, "%d %%", (int) (p + 0.5));
    return b;
}
bool paramFromText (int id, const std::string& t, double& n)
{
    const auto& s = spec (id);
    auto lower = [] (std::string x) { for (auto& c : x) c = (char) std::tolower ((unsigned char) c); return x; };
    if (s.names != nullptr) for (int i = 0; i <= s.steps; ++i) if (lower (t) == lower (s.names[i])) { n = (double) i / s.steps; return true; }
    const auto at = t.find_first_of ("+-.0123456789");
    if (at == std::string::npos) return false;
    double p = std::atof (t.c_str() + at);
    if (id == kFormant && lower (t).find ("dark") != std::string::npos) p = -std::abs (p);
    n = std::clamp (s.toNormal (p), 0.0, 1.0);
    return true;
}

Settings ParamValues::settings() const noexcept
{
    Settings s;
    s.inputDb = (float) plain (kInput);  s.outputDb = (float) plain (kOutput);
    s.mix = (float) plain (kMix) * 0.01f;  s.formant = (float) plain (kFormant) * 0.01f;  s.glue = (float) plain (kGlue) * 0.01f;
    s.mode = (Mode) (int) plain (kMode);  s.voices = (int) (plain (kVoices) + 0.5);
    s.chorus = plain (kChorus) > 0.5;  s.octave = plain (kOctave) > 0.5;  s.harmony = plain (kHarmony) > 0.5;
    s.follow = plain (kFollow) > 0.5;  s.bypass = plain (kBypass) > 0.5;
    return s;
}
std::unique_ptr<Steinberg::Vst::Parameter> makeParameter (int id) { return std::make_unique<PanelParameter> (id); }

const std::vector<FactorySound>& factorySounds()
{
    static const std::vector<FactorySound> f {
        //  nombre                 mix  form glue modo voces chorus octave harmony
        { "Headquarters",           75,    0,  45, 2, 2, true,  false, true  },
        { "Clear Talk Lead",       100,   10,  30, 0, 1, false, false, false },
        { "Warm Talkbox",           90,  -15,  55, 0, 2, true,  false, false },
        { "Glass Choir",            85,   25,  40, 1, 4, true,  true,  true  },
        { "Thick Hook",             80,   -5,  80, 2, 4, true,  true,  true  },
        { "Dark Robot",            100,  -55,  70, 2, 3, false, true,  false },
        { "Air Under The Voice",    35,   30,  35, 1, 3, true,  false, true  },
        { "Doubler",                25,    0,  20, 0, 2, true,  false, false },
        { "Wide Stack",             60,   10,  60, 1, 4, true,  true,  true  } };
    return f;
}
} // namespace vox
