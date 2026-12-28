#pragma once

#include "IPlug_include_in_plug_hdr.h"

class Soarius;

namespace soarius {

/** Fills an empty window with the bars, the grid and the settings. */
void layOutEditor(iplug::igraphics::IGraphics& graphics, Soarius& plugin);

}  // namespace soarius
