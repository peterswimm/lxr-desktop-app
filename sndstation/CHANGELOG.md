# Changelog

## Unreleased

For a player, on a handheld's launcher or any CLAP host:

- **Maschine Mikro MK2.** A Mikro plugged in plays the seven tracks from its pads, edits their steps and turns their sound settings, in the app (not the CLAP plugin). `"mikro": false` in settings.json leaves it alone. Its other buttons record, erase, copy, solo, pick the pattern, set length, shuffle, tempo and volume, and change screen. The new buttons are not yet tried with a unit. The mapping is a `mikro.layout.json` that can be edited.
- **Launchkey Mini MK4 25.** A Novation Launchkey Mini MK4 25 plugged in is a panel too, in the app (not the CLAP plugin): pads are the tracks or steps, keys play tracks, knobs turn eight sound settings, named on its screen. `"mikro": false` turns it off with the Mikro. The mapping is a `launchkey.layout.json` that can be edited. Not yet tried with a unit.
- **Stream Deck +.** A Stream Deck + plugged in is a panel too: keys are the tracks or steps, dials turn settings, dial pushes play, switch to steps, mute and pick the next one. `"mikro": false` turns it off with the Mikro. Not yet tried with this app.
- **The plugin is complete for a unit.** `/usr/lib/clap/lxr.clap` now has remote-controls pages (58 of eight controls, in the SOUND screen's grouping, with the sequencer and a Settings page), six presets (the init kit and the starter set: all sixteen patterns, and house, techno, breakbeat and electro), and its license (GPL-3.0-only). Its parameters are named `Module/Param`. Its vendor is Fux Capacity, its version the package's, and its URL and manual are LXR's page on fuxcapacity.com. Parameter ids are unchanged, so saved projects and automation load as before. Rated 100 by `sndstation-clapcheck --level conformant` on arm64. Not yet tried on a handheld.

- **A session that cannot be read is kept.** A damaged session, or one saved by a newer LXR, was replaced by the starter set, which quitting then wrote over it. The file is now moved aside unchanged, to `<name>.lxr.unreadable` (then `.unreadable-2` and on), and a message says so; if it cannot be moved, LXR does not save over it. A damaged file no longer loads in part, in the app or the plugin, and a newer format is refused. Not yet tried on a handheld.

For a packager:

- `make-deb.sh` passes the package's version to the plugin build (`-DLXR_PLUGIN_VERSION`), so the descriptor says the version the package does.

## 0.2.1 (2026-12-24)

The package is `toilville-sndstation-lxr` 0.2.1-1.

For a player:

- **ABOUT screen.** A sixth screen, after PROJECT: the version (the package's), what the sound is and the license, then the unit it runs on (board, SoC, the unit's id and the battery, as the launcher's ABOUT reads them) and a QR code of the manual's address, for a phone. The QR is made once in the source by `sndstation/tools/about-qr.py` (`qrencode`) and checked by the `lxr-about-qr` test. Drawn headless on an RG35XX SP (H700), where it read the board, SoC, unit id and battery; not yet played on a handheld.
- **Keyboard keys.** On the Save as and Rename keys, the two empty keys at the left of the bottom row are no longer drawn as keys: the package is built against sndstation main, which has that fix.

For a reader:

- **The manual.** The "On sndstation handhelds" section of `native/README.md`, the page the QR opens, now has a section and a picture for every screen and panel: SEQ, STEP, SOUND, PATTERN, PROJECT, ABOUT, the menu, the Font list, the Load list and Save as, each with its buttons. The pictures are in `sndstation/docs/shots/`, made by `sndstation/tools/docs-shots.sh` on Linux arm64; the `lxr-docs` test stops when a screen has no picture or no section.

## 0.2.0 (2026-12-23)

The package is `toilville-sndstation-lxr` 0.2.0-1, the first release out of beta. It sorts above every 0.2.0~beta package, so a unit on a beta takes it on its next update.

For a player:

- **Projects.** PROJECT gains Load and Save as. Save as names the project with the on-screen keys and saves it in `~/.local/share/lxr/projects`; from then on that file is the one saved every 30 seconds and on quit, and it is open again at the next start. Load lists the untitled session, your projects and the starter projects; the project open is saved before another opens. In the list X renames a project and Y, pressed twice, deletes one that is not open, into `projects/.deleted`. Not yet tried on a handheld.
- **Starter set.** A new session starts with sixteen patterns of our own on the init kit: house in 1-4 (pattern 1 is the demo beat it started with before), techno in 5-8, breakbeat in 9-12 and electro in 13-16. The read-only starter projects STARTER SET, HOUSE, TECHNO, BREAKBEAT and ELECTRO open as your own copy, MY HOUSE and so on.

For a packager:

- The old-name transitional packages lxr and lxr-sndstation are no longer built; install toilville-sndstation-lxr.

## 0.2.0-beta.5 (2026-12-23)

The package is `toilville-sndstation-lxr` 0.2.0~beta.5-1.

For a player:

- **Home menu.** A Menu tap opens the home menu: Return, Font and Quit. Up and Down pick, A does the row, B or another Menu tap closes it. Before, a tap did nothing. Another button pressed while Menu is down cancels the tap and the hold, so Menu + Volume is brightness only. Not yet tried on a handheld.
- **Font list.** PROJECT's Font row lists Atkinson Hyperlegible, then every family in the shared user folder (`~/.local/share/fonts`) and the system's font folders. A pick is drawn in at once. A family wider than Atkinson is drawn smaller, sized to fit the screens laid out for Atkinson, and the sample line in the list is drawn whole.
- **Fonts.** LXR is drawn in Atkinson Hyperlegible Next and Mono, Fux Capacity's faces, in place of Open Sans. Without them it does not start.
