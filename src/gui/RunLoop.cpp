#include "RunLoop.h"
#include "public.sdk/source/vst/vstgui_linux_runloop_support.h"

/*  Sustituye a vstgui_linux_runloop_support.cpp del SDK 3.8.1. Aquel cambia el bucle cada vez que el host llama a setHostContext(),
    también con una ventana abierta: los temporizadores que ya estaban registrados se destruyen sin avisar al host, que los sigue
    llamando y se cierra. Aquí el bucle se conserva mientras haya ventanas o el host siga siendo el mismo.                          */
namespace Steinberg::Linux
{
bool setupVSTGUIRunloop (FUnknown* hostContext)
{
    static void* known = nullptr;
    auto* f = VSTGUI::getPlatformFactory().asLinuxFactory();
    FUnknownPtr<IRunLoop> loop (hostContext);
    if (f == nullptr || ! loop) return false;
    if (vox::HostRunLoop::busy() || (known == loop.get() && f->getRunLoop() != nullptr)) return true;
    known = loop.get();
    f->setRunLoop (VSTGUI::makeOwned<vox::HostRunLoop> (hostContext));
    return true;
}
}
