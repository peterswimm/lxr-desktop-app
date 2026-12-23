# fux-fonts

Fux Capacity's fonts for sndstation apps (b-rolla, LXR, gc-host's video demo, oplsdt).

Each app is drawn in Atkinson Hyperlegible, which it carries: Next for text, Next ExtraBold for bold, and Mono for figures. It does not start without them. A person may pick another family in the app's **Font** list. The choice is kept once, for every app.

## What the Font list shows

- **Atkinson Hyperlegible**, always first.
- **The shared user folder**: `$XDG_DATA_HOME/fonts`, or `~/.local/share/fonts` when that is unset. Copy a `.ttf` or `.otf` file there, in any subfolder, and every app lists it.
- **The system's fonts**: `/usr/local/share/fonts` and `/usr/share/fonts` on Linux; `~/Library/Fonts`, `/Library/Fonts` and `/System/Library/Fonts` on macOS; `%WINDIR%\Fonts` on Windows.

A family is listed when its regular face opens and has Latin letters and figures. These are left out:

- every JetBrains family;
- families that are only italic;
- emoji and symbol fonts;
- the system's hidden faces, whose names start with ".".

A family uses its Bold face for bold, or its regular face when it has no Bold. Figures stay in Atkinson Mono unless the family is fixed-width.

The apps' screens are laid out for Atkinson, so a picked family is **sized to fit**: each role's size shrinks by how much wider the face draws a set of typical labels, hints and values than Atkinson does, taking the widest of them. A family no wider than Atkinson keeps the app's sizes, and nothing is ever enlarged. `fit()` gives the factors. `apply()` keeps the app's own sizes, so switching back and forth does not shrink twice.

The highlighted family is shown in its own face under the list. A picks it, and B closes the list.

## Where the choice is kept

`$XDG_CONFIG_HOME/fux-capacity/fonts.json`, or `~/.config/fux-capacity/fonts.json` when that is unset:

```json
{ "family": "DejaVu Sans" }
```

If the chosen family is no longer on the machine, or one of its files will not open, the app draws in Atkinson and says so on stderr. A file that is not a choice also means Atkinson.

## Why every face is opened first

The SDK's `gfx::init` falls back to the platform's face, JetBrains Mono, when a style's font will not open. So this library opens each face before it gives it to the SDK, and uses Atkinson's in place of any face that fails.

## In an app

Copy this repository, at a tag, to `third_party/fux-fonts/` (its `LICENSE` with it), then add it after the SDK:

```cmake
add_subdirectory(third_party/fux-fonts)
target_link_libraries(my-app PRIVATE fux::fonts)
```

```cpp
#include <fux/font_picker.h>

// At start, before the Window opens: Atkinson from the app's folders, then the saved choice.
fux::fonts::Faces atkinson;
std::string used, why;
if (!fux::fonts::start(appFontDirs, &atkinson, &used, &why)) {
    std::fprintf(stderr, "my-app: %s\n", why.c_str());
    return 1;
}

// The menu's Font item:
std::vector<std::string> dirs{fux::fonts::userDir()};
for (const auto& d : fux::fonts::systemDirs()) dirs.push_back(d);
picker.open(fux::fonts::scan(dirs, atkinson), fux::fonts::loadChoice());

// While it is open, keys go to it; on Chose:
const auto& f = picker.chosen();
fux::fonts::saveChoice(f.bundled ? "" : f.name, &why);
fux::fonts::apply(f.faces, atkinson, renderer);   // takes effect at once

// Each frame, after the screen:
picker.draw(renderer);
```

`apply` with a renderer calls `gfx::shutdown()` and `gfx::init()`, so the SDK measures and draws text again in the new face. An app that keeps its own text widths across frames should measure them again.

## Building and testing it alone

```sh
cmake -S . -B build -DSNDSTATION_DIR=/path/to/sndstation
cmake --build build
ctest --test-dir build --output-on-failure
./build/fux-fonts-list            # what the Font list would show here, and how long the search took
```

The tests read Atkinson from `tests/fonts/`, which holds a copy for the tests only, and the SDK's own `fonts/`. That folder holds a JetBrains family, which must never be listed, and Press Start 2P, which must be. Set `FUX_PICKER_SHOT=file.bmp` to keep the list as `test_picker` draws it.

## License

0BSD (`LICENSE`): it goes into GPL-3, 0BSD and Apache-2.0 apps alike. The Atkinson Hyperlegible faces in `tests/fonts/` are under the SIL Open Font License 1.1, whose text is beside them.