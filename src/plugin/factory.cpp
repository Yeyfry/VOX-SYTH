#include "Plugin.h"
#include "version.h"
#include "public.sdk/source/main/pluginfactory.h"

BEGIN_FACTORY_DEF (stringCompanyName, stringCompanyWeb, stringCompanyEmail)
    DEF_CLASS2 (INLINE_UID_FROM_FUID (vox::kPluginUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName, 0,
                "Fx|Vocals|Pitch Shift", VOX_VERSION, kVstVersionString, vox::Plugin::create)
END_FACTORY
