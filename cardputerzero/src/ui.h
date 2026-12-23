#pragma once

// Draws et01's screens (320 x 170, the CardputerZero's panel) from the
// app's state, in the house mech livery (SP-01 / HM-01): graphite and grey,
// yellow #FFCC00 accents, red-orange #FF5533 for warning lines and labels,
// red for faults, ET-01 knocked out of a yellow title band with hazard
// stripes (polygons), 45-degree cuts and the chamfered stroke font. The tag
// pixels are drawn in paper colours. The same code renders the PNG previews
// on a PC (et01 --previews).

#include "app.h"
#include "gfx.h"

namespace et {

namespace pal {
constexpr Color bezel  = rgb(8, 9, 11);
constexpr Color face   = rgb(21, 23, 26);       // #15171A
constexpr Color panel  = rgb(31, 35, 40);       // #1F2328
constexpr Color dim    = rgb(46, 50, 58);
constexpr Color mid    = rgb(120, 126, 138);
constexpr Color grey   = rgb(167, 171, 177);    // #A7ABB1: light parts are grey, never white
constexpr Color text   = rgb(242, 242, 236);
constexpr Color yellow = rgb(255, 204, 0);      // #FFCC00 (never orange)
constexpr Color warn   = rgb(255, 85, 51);      // #FF5533: warning lines and labels only
constexpr Color fault  = rgb(230, 30, 30);      // faults
// The e-paper as it looks (screen colours only)
constexpr Color paper  = rgb(244, 241, 232);    // #F4F1E8
constexpr Color ink    = rgb(22, 24, 27);       // #16181B
constexpr Color red    = rgb(200, 16, 46);      // #C8102E
constexpr Color tagYellow = rgb(227, 181, 5);   // #E3B505: the tag's yellow, darker than the house yellow
}  // namespace pal

// The whole frame. blink: a 2 Hz phase for the caret, the selection and the cursor.
void drawApp(Canvas& cv, App& app, bool blink);

// The launcher icon (100 x 100) on a plain background colour (the previews
// draw it twice, on black and on white, to recover the alpha)
void drawIcon(Canvas& cv, Color background);

}  // namespace et
