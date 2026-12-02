#pragma once

// The modes of the et01 binary besides the app itself (main.cpp dispatches)

#include <string>

namespace et {

// et01 --selftest: the app's logic on a PC or under qemu, no screen, no radio
int runSelftest();

// et01 --previews DIR [--icon PATH]: every screen as DIR/et01-<screen>.png
// (2x) from the built-in registry and templates and a simulated tag, and the
// launcher icon (100 x 100 RGBA)
int runPreviews(const std::string& dir, const std::string& iconPath);

}  // namespace et
