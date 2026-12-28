#pragma once
/*  Ventana del plugin: une el host (IPlugView) con el panel. Redimensionable desde la esquina conservando la proporción. */
#include "Panel.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"

namespace vox
{
class Editor : public Steinberg::Vst::VSTGUIEditor, public Steinberg::IPlugViewContentScaleSupport
{
public:
    explicit Editor (Plugin&);
    bool PLUGIN_API open (void* parent, const VSTGUI::PlatformType&) override;
    void PLUGIN_API close() override;
    Steinberg::tresult PLUGIN_API onSize (Steinberg::ViewRect*) override;
    Steinberg::tresult PLUGIN_API canResize() override { return Steinberg::kResultTrue; }
    Steinberg::tresult PLUGIN_API checkSizeConstraint (Steinberg::ViewRect*) override;
    Steinberg::tresult PLUGIN_API setContentScaleFactor (ScaleFactor) override;
    void resizeTo (double scale);
    void parameterMenu (int id, double x, double y);

    OBJ_METHODS (Editor, VSTGUIEditor)
    DEFINE_INTERFACES
        DEF_INTERFACE (Steinberg::IPlugViewContentScaleSupport)
    END_DEFINE_INTERFACES (VSTGUIEditor)
    REFCOUNT_METHODS (VSTGUIEditor)
private:
    Steinberg::ViewRect sizeFor (double scale) const;
    Plugin& plugin;
    VSTGUI::SharedPointer<Panel> panel;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> clock;
    double content = 1;
};
} // namespace vox
