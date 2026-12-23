// Fux Capacity's faces for a sndstation app. Atkinson Hyperlegible is the
// default and the app carries it: Next for text, its ExtraBold (the brand's
// 800) for bold, Mono for figures. A person may pick another family from
// the shared user folder or the system's, and that choice is kept once for
// every app.
//
// A JetBrains face is never listed or drawn. The SDK's gfx::init falls back
// to JetBrains Mono when a style's font will not open, so every face is
// opened here before the SDK is given it.
#pragma once

#include <string>
#include <vector>

struct SDL_Renderer;

namespace fux::fonts {

// One face for each of the SDK's three roles (sndstation::Style::font).
struct Faces {
    std::string sans, bold, mono;
};

// A family found on the machine.
struct Family {
    std::string name;      // as the font names itself: "Atkinson Hyperlegible", "DejaVu Sans"
    Faces faces;           // mono is Atkinson Mono unless the family is fixed-width
    bool bundled = false;  // the app's own Atkinson
};

constexpr const char* kAtkinson = "Atkinson Hyperlegible";
constexpr const char* kSansFile = "AtkinsonHyperlegibleNext-Regular.ttf";
constexpr const char* kBoldFile = "AtkinsonHyperlegibleNext-ExtraBold.ttf";
constexpr const char* kMonoFile = "AtkinsonHyperlegibleMono-Regular.ttf";

// The app's Atkinson: the first of `dirs` that holds all three files and
// where SDL_ttf opens each. False, with every folder tried in `why`, when
// none does; the app then does not start.
bool findAtkinson(const std::vector<std::string>& dirs, Faces* out, std::string* dir,
                  std::string* why);

// The shared user folder: $XDG_DATA_HOME/fonts, else ~/.local/share/fonts.
std::string userDir();
// The system's font folders that exist on this machine.
std::vector<std::string> systemDirs();

// Every family in `dirs` (searched through) with a regular face that opens,
// sorted by name, after Atkinson, which is always first. A family's bold is
// its Bold face, else its regular. Left out: italic-only families, faces
// without Latin letters and figures (emoji, symbols), the system's hidden
// ones (a name starting with ".") and every JetBrains family.
std::vector<Family> scan(const std::vector<std::string>& dirs, const Faces& atkinson);

// The saved choice, a family's name; "" is Atkinson. It lives in
// $XDG_CONFIG_HOME/fux-capacity/fonts.json, else ~/.config/fux-capacity/.
std::string loadChoice();
bool saveChoice(const std::string& family, std::string* why);

// The faces for `choice` among `families`; Atkinson when the choice is "" or
// not there, which `note` then says.
Faces resolve(const std::string& choice, const std::vector<Family>& families,
              const Faces& atkinson, std::string* note);

// How much each face's sizes shrink so a line is no wider than in Atkinson,
// which the apps' screens are laid out for: 1 for Atkinson and for any face
// no wider than it, less for a wider one. Never more than 1.
struct Fit {
    float sans = 1, bold = 1, mono = 1;
};
Fit fit(const Faces& want, const Faces& atkinson);

// Opens each of `want`'s faces and sets them in the SDK's style; a face that
// will not open is replaced by Atkinson's. Each role's size is the app's own
// size times fit() for its face, so a wide family never overflows a screen;
// the app's own sizes are kept, so applying again does not shrink twice.
// With a renderer, the SDK's fonts are loaded again now; without one, the
// Window loads them when it opens. Returns the faces set.
Faces apply(const Faces& want, const Faces& atkinson, SDL_Renderer* live);

// At start: Atkinson from `dirs`, then the saved choice over it (the folders
// are searched only when a choice is saved). False, with `why`, without
// Atkinson. `used` is the family drawn in.
bool start(const std::vector<std::string>& dirs, Faces* atkinson, std::string* used,
           std::string* why);

// True when a file opens in SDL_ttf as a font.
bool opens(const std::string& file);

}  // namespace fux::fonts
