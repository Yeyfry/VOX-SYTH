#include "Editor.h"
#include "pluginterfaces/vst/ivstcontextmenu.h"
#include <cmath>
#if SMTG_OS_LINUX
 #include "RunLoop.h"
#endif

using namespace Steinberg;
using namespace VSTGUI;

namespace vox
{
static void releaseLoop()
{
   #if SMTG_OS_LINUX
    HostRunLoop::release();
   #endif
}
Editor::Editor (Plugin& p) : VSTGUIEditor (&p), plugin (p) { setRect (sizeFor (plugin.uiScale)); }

ViewRect Editor::sizeFor (double s) const { return { 0, 0, (int32) std::lround (Panel::W * s * content), (int32) std::lround (Panel::H * s * content) }; }

bool PLUGIN_API Editor::open (void* parent, const PlatformType& type)
{
    const auto r = getRect();
    frame = new CFrame (CRect (0, 0, r.getWidth(), r.getHeight()), this);
    frame->setTransparency (false);
    frame->setBackgroundColor (CColor (12, 10, 12));
    IPlatformFrameConfig* config = nullptr;
   #if SMTG_OS_LINUX
    X11::FrameConfig x11;
    HostRunLoop::acquire (plugFrame);
    x11.runLoop = getPlatformFactory().asLinuxFactory()->getRunLoop();
    config = &x11;
   #endif
    panel = makeOwned<Panel> (plugin, Panel::Host { [this] (double s) { resizeTo (s); }, [this] (int id, double x, double y) { parameterMenu (id, x, y); } });
    panel->setViewSize (CRect (0, 0, r.getWidth(), r.getHeight()), false);
    panel->remember();                                              // el marco se queda con una referencia y nosotros con otra
    frame->addView (panel);
    if (! frame->open (parent, type, config)) { panel = nullptr; frame->forget(); frame = nullptr; releaseLoop(); return false; }
    plugin.engine().scopeOn = true;
    clock = makeOwned<CVSTGUITimer> ([this] (CVSTGUITimer*) { if (panel) panel->tick(); }, 33);
    return true;
}
void PLUGIN_API Editor::close()
{
    plugin.engine().scopeOn = false;
    if (clock) { clock->stop(); clock = nullptr; }
    panel = nullptr;
    if (frame) { auto* f = frame; frame = nullptr; f->removeAll (true); f->close(); releaseLoop(); }
}

tresult PLUGIN_API Editor::onSize (ViewRect* r)
{
    if (r == nullptr) return kInvalidArgument;
    const auto result = VSTGUIEditor::onSize (r);
    if (panel) { panel->setViewSize (CRect (0, 0, r->getWidth(), r->getHeight()), true); panel->invalid(); }
    if (r->getWidth() > 100) plugin.uiScale = (float) std::clamp (r->getWidth() / (Panel::W * content), 0.4, 2.5);
    return result;
}
tresult PLUGIN_API Editor::checkSizeConstraint (ViewRect* r)
{
    if (r == nullptr) return kInvalidArgument;
    // Manda el lado que más cambió: así se puede tirar de cualquier borde
    const double w = r->getWidth(), h = r->getHeight() * Panel::W / Panel::H, was = getRect().getWidth();
    const double s = std::clamp ((std::abs (w - was) >= std::abs (h - was) ? w : h) / (Panel::W * content), 0.5, 2.0);
    r->right = r->left + (int32) std::lround (Panel::W * s * content);
    r->bottom = r->top + (int32) std::lround (Panel::H * s * content);
    return kResultTrue;
}
void Editor::resizeTo (double s)
{
    auto r = sizeFor (s);
    if (plugFrame == nullptr || plugFrame->resizeView (this, &r) != kResultTrue) return;
    if (getRect().getWidth() != r.getWidth()) onSize (&r);        // algunos hosts no llaman a onSize
}
tresult PLUGIN_API Editor::setContentScaleFactor (ScaleFactor f)
{
    if (! (f > 0.2f && f < 8.0f)) return kInvalidArgument;
    if (std::abs (f - content) < 0.001) return kResultOk;
    content = f;
    auto r = sizeFor (std::clamp ((double) plugin.uiScale.load(), 0.5, 2.0));
    if (frame != nullptr) { if (plugFrame) plugFrame->resizeView (this, &r); } else setRect (r);
    return kResultOk;
}
void Editor::parameterMenu (int id, double x, double y)
{
    FUnknownPtr<Vst::IComponentHandler3> h (plugin.getComponentHandler());
    if (! h) return;
    const auto tag = (Vst::ParamID) id;
    if (auto m = Steinberg::owned (h->createContextMenu (this, &tag))) m->popup ((UCoord) x, (UCoord) y);
}
} // namespace vox
