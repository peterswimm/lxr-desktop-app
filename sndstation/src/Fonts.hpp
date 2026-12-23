#pragma once
#include <string>

#include <fux/fonts.h>

namespace lxrapp {

// The app is drawn in Fux Capacity's faces (fonts/), and only those: Atkinson
// Hyperlegible Next for text, its ExtraBold (the brand's bold, 800) for bold, and
// Atkinson Hyperlegible Mono for figures, named through sndstation's style for the
// SDK's three faces, so set them before the Window opens, when the fonts are loaded.
//
// The SDK falls back to the platform's own face (JetBrains Mono) for a style font
// that will not open, so the files are opened here first. When they are not found,
// or do not open, this says why and returns false, and the app does not start
// rather than draw in another face.
//
// A family picked in the Font list (PROJECT; third_party/fux-fonts) is drawn in
// instead, when it is still on the machine; Atkinson is needed either way.
//
// Where it looks for Atkinson, in order:
//   $LXR_FONT_DIR                           when set, the only place looked
//   <bin>/../share/lxr/fonts     installed
//   <bin>/fonts                             a folder beside the binary
//   the source tree's fonts/                a build tree, run in place
// `atkinson` is Atkinson's three files; `used` the family drawn in.
bool useFuxFonts(fux::fonts::Faces* atkinson, std::string* used, std::string* why);

} // namespace lxrapp
