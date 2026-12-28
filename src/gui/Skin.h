#pragma once
/*  Imágenes y letras del panel. Las imágenes van dentro del plugin a 2688 x 1512 y se reducen una sola vez al tamaño exacto en
    píxeles de la ventana (promedio por área): se ven nítidas a cualquier tamaño y en pantallas Retina o 4K.
    Las letras se dibujan como contornos vectoriales: el panel es idéntico en Windows, macOS y Linux.                          */
#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cgraphicstransform.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace vox
{
struct Picture { int w = 0, h = 0; std::vector<unsigned char> rgba; bool ok() const { return w > 0; } };

class Skin
{
public:
    enum Id { bgA, bgB, modeA, modeB, count };
    /** Reduce (o amplía) una zona de la imagen a w x h píxeles. scale: píxeles por punto de la ventana. */
    VSTGUI::SharedPointer<VSTGUI::CBitmap> render (Id, double x, double y, double w, double h, int pw, int ph, double scale) const;
    static std::shared_ptr<const Skin> shared();                  // las imágenes decodificadas se comparten entre instancias
    Skin();
private:
    Picture picture[count];
};

class Letters
{
public:
    enum Weight { regular, medium };
    enum Align { left, centre, right };
    Letters();
    ~Letters();
    double width (const std::string& utf8, double size, Weight) const;
    /** y es la línea media de las mayúsculas, para alinear sin sorpresas. glow > 0 añade un halo del color dado. */
    double draw (VSTGUI::CDrawContext&, const std::string& utf8, double x, double y, double size, Weight, VSTGUI::CColor, Align = left, double glow = 0, VSTGUI::CColor halo = {});
private:
    struct Font;
    std::unique_ptr<Font> font[2];
    VSTGUI::CGraphicsPath* glyph (VSTGUI::CDrawContext&, int weight, uint32_t code);
    std::map<uint64_t, VSTGUI::SharedPointer<VSTGUI::CGraphicsPath>> cache;
};
} // namespace vox
