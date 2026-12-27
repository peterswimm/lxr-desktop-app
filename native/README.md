# LXR as CLAP and VST3 plugins

The LXR V2 drum machine's sound engine and sequencer as an instrument plugin for
Linux, macOS and Windows, in CLAP and VST3 format. It is the same port as the
[RNBO version for Ableton Move](../rnbo/README.md), compiled to C++: the codebox sources
in `rnbo/src` stay the one place the port is written, and a translator turns them into
the C++ in `native/generated`. The native build is checked against the firmware with the
same tests as the RNBO version.

What the plugin has:

- The seven LXR voices (Drum 1-3, Snare, Cymbal, Closed and Open Hihat) and the FX bus,
  played by MIDI notes.
- All 227 LXR sound parameters as automatable plugin parameters, grouped by voice.
- The LXR sequencer: 16 patterns of 7 tracks with up to 64 steps, per-step velocity,
  probability, note, flam, micro timing and two parameter locks, shuffle, Euclid
  generator, mutes and recording. It follows the host's transport, or runs on its own
  clock.
- Two stereo outputs, Main and Aux, as on the hardware: each voice's **Out** parameter
  sends it to Main, Aux, one side of either, or the FX bus.
- The sequencer's notes on a MIDI output, if you want them for other instruments.
- Everything (sound, patterns, settings) saved with the host's project.

There is no plugin window yet. Hosts show their generic parameter editor instead.

The same engine and sequencer also run as an app for sndstation handhelds, with a step
grid and the handheld's buttons: see [On sndstation handhelds](#on-sndstation-handhelds).

## Building

You need Git, CMake 3.27 or newer (clap-wrapper 0.17 needs it) and a C++17 compiler
(GCC, Clang, Xcode or Visual Studio).

```
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --config Release --parallel
```

The plugins end up in `native/build/plugins/` (on Windows in its `CLAP` and `VST3`
folders): `LXR.clap` and `LXR.vst3`. On macOS they are universal (Apple Silicon and
Intel) and not signed; if macOS refuses to load a downloaded copy, clear its quarantine
flag with `xattr -dr com.apple.quarantine LXR.clap LXR.vst3`.

Configuring downloads [clap-wrapper](https://github.com/free-audio/clap-wrapper) 0.17.0,
the [CLAP](https://github.com/free-audio/clap) 1.2.10 headers and the
[VST3 SDK](https://github.com/steinbergmedia/vst3sdk) 3.8.0. To use checkouts you
already have, pass `-DCLAP_WRAPPER_ROOT=`, `-DCLAP_SDK_ROOT=` and `-DVST3_SDK_ROOT=`.
`-DLXR_PLUGIN_FORMATS="CLAP;VST3;AUV2"` adds an Audio Unit on macOS (untested).

Copy the plugins where your host looks for them:

| | CLAP | VST3 |
|---|---|---|
| Linux | `~/.clap` | `~/.vst3` |
| macOS | `~/Library/Audio/Plug-Ins/CLAP` | `~/Library/Audio/Plug-Ins/VST3` |
| Windows | `C:\Program Files\Common Files\CLAP` | `C:\Program Files\Common Files\VST3` |

The workflow `.github/workflows/native-plugins.yml` builds all three systems on GitHub and
keeps the results as downloadable artifacts of each run. On a Forgejo with Linux runners
only, it builds and checks the Linux plugins and leaves macOS and Windows to GitHub.

## Playing it

**Notes.** By default the voices are on the General MIDI drum notes, on any channel:

| Voice | Notes |
|---|---|
| Drum 1 | 35, 36 (kick) |
| Drum 2 | 41, 43, 45 (low toms) |
| Drum 3 | 47, 48, 50 (high toms) |
| Snare | 37-40 |
| Cymbal | 49, 51, 52, 55, 57, 59 |
| Closed Hihat | 42, 44 |
| Open Hihat | 46 |

With **Note Input** set to *Channels 1-7*, MIDI channels 1-7 play the seven voices and
the note number is the pitch, as on the LXR's MIDI input; channel 10 still plays the GM
drum notes. Played notes are recorded into the pattern while **Record** is on and the
sequencer runs.

**Sequencer clock.** *Host transport* (the default): the sequencer plays while the host
plays, at the host's tempo and on its grid. Starting, or a loop or jump, starts the step
at the host's position (or the next 16th). *Own clock*: **Play** starts and stops it at
**Tempo**. *Off*: notes only.

**Patterns.** **Pattern** picks the pattern (1-16). While the sequencer runs, the change
happens at the end of the current pattern, as on the LXR. **Shuffle** is the playing
pattern's shuffle.

**Step editor.** The patterns are edited through parameters, since there is no window:
**Edit Track** and **Edit Step** pick a step, and **Step On**, **Step Velocity**,
**Step Probability**, **Step Note**, **Step Flam**, **Step Shift** (micro timing) and the
two **Step Lock** target/value pairs show and change it. **Track Length** and the
**Euclid** parameters work on the edit track; changing a Euclid parameter rewrites the
track, like the LXR's Euclid page. These parameters show the pattern rather than set the
sound, so they are not automatable. A generic editor isn't a comfortable way to
program patterns. A plugin window with a step grid is the obvious next step.

**Outputs.** *Aux also in Main* (the default) gives the whole kit on the Main output,
for hosts that only use the first output. *Main and Aux separate* keeps voices routed
to Aux off Main.

**MIDI out.** With **Sequencer MIDI Out** on, the sequencer's notes (one MIDI channel per
voice, 1-7) and pattern changes (program change on channel 8) go to the plugin's MIDI
output.

## What a host sees

**The plugin.** LXR (`io.github.peterswimm.lxr`), by Fux Capacity, the version of the build
(the package's, when `make-deb.sh` builds it), with LXR's page on the Fux Capacity site,
<https://fuxcapacity.com/lxr/>, as its URL and manual. It has no GUI of its own: the
parameters, the remote-controls pages and the presets below are how a host without a
screen for it, a handheld's launcher among them, plays it. It says its license (GPL-3.0-only,
`clap.license`). The vendor is "Fux Capacity", the name the site and the apps' texts use.

**Parameters.** Each is named `Module/Param`, with its module set to `Module`, so a host
that shows only the name still shows the group: `Drum1/Wave`, `Snare/Filter Type`,
`FX/Mix`, `Sequencer/Tempo (own clock)`, `Sequencer/Step/On`, `Global/Note Input`. The
ids are the same as ever, so saved projects and automation still find their parameters.

**Remote controls.** 58 pages of up to eight controls, in the grouping of the handheld
app's SOUND screen (see [SOUND](#sound)); every sound parameter is on one.

| Section | Pages |
|---|---|
| Drum 1, Drum 2, Drum 3 | OSC, AEG, MOD, FM, TRANS, FILTER, LFO, MIX |
| Snare | OSC, AEG, MOD, TRANS, FILTER, LFO, MIX |
| Cymbal, Hihat | OSC, AEG, MOD, FM, TRANS, FILTER, LFO, MIX |
| FX bus | FX (type, out, dry/wet), Drive, RingMod, Comp, Delay (each with its own four or five controls), KIT (the kit-wide sample rate) |
| Sequencer | Transport (tempo, play, pattern, shuffle, record), Mutes (the seven voices), Step (the step editor), Locks (the step's two parameter locks, track length, Euclid) |
| Settings | Sequencer Clock, Note Input, Outputs, Sequencer MIDI Out: how it is played, not what is played |

**Presets.** Six, in the plugin itself (preset discovery, loaded through `clap.preset-load`),
each naming the plugin: *Init Kit*, the init kit with empty patterns, and the starter set
the handheld app starts with, on the init kit: *Starter Set* (all sixteen patterns, 120
BPM), and *House* (124), *Techno* (132), *Breakbeat* (136) and *Electro* (124), four
patterns each in 1-4. A preset is a whole state, so loading one puts the init kit back
and replaces the patterns; the host's own settings (Sequencer Clock, Play, Note Input,
Outputs, MIDI Out) stay as they were. The port has no other sounds to offer: the
firmware's kits are files on its SD card and none ships with it.

**On a handheld.** A host that has hardware answers `clap.embedded-hardware/2`; an ordinary
host answers null. LXR then logs which unit it is on, and takes nothing of its controls or
screen: it does not ask for the extension's events, claims no display and sends no
outputs, so it does not list the `embedded-hardware` feature. The extension's header, and
`clap.license`'s, are copies of the drafts' in `native/third_party/clap-draft/`, since the
CLAP headers clap-wrapper brings are 1.2.10.

## How it works

```
native/
  tools/codebox2cpp.py      rnbo codebox -> generated/LxrEngine.hpp, LxrSeq.hpp, LxrParams.hpp
  generated/                the translated engine, sequencer and parameter table (committed)
  core/codebox_rt.hpp       the few codebox types and functions the translation uses
  core/LxrInstrument.*      parameters, notes, transport, step editor, MIDI out, state
  plugin/lxr_clap.cpp       the CLAP plugin
  plugin/lxr_clap_entry.cpp its entry point (clap-wrapper builds the VST3 from it)
  test/lxr_native.cpp       driver for the firmware comparisons
  test/clap_host_test.cpp   loads LXR.clap as a host does
```

`codebox2cpp.py` translates the codebox subset the RNBO sources use into a C++ class
with every number a `double`, as in codebox, so the C++ does the same arithmetic as the
RNBO version. The engine emulates the firmware's float32 and 16-bit arithmetic, so
the native code is built without fused multiply-add contraction and without fast math
(`-ffp-contract=off -fno-fast-math`); with them it would drift from the firmware.
After changing anything in `rnbo/src`, run `python3 rnbo/tools/build.py` and
`python3 native/tools/codebox2cpp.py` (or build the `lxr-generate` target).

As on the hardware, the engine renders 64-sample blocks and the sequencer runs the
firmware's 96 ppq clock in 0.25 ms systicks. Following a host, the sequencer's clock
advances by the host's song position instead of wall-clock time, so it stays locked to
the host's grid at any tempo, including fractional ones (the LXR's own clock works in
whole BPM). Steps take effect at the engine's next 64-sample block, as on the LXR: at
48 kHz, within 1.3 ms of the grid.

`LxrInstrument` has no plugin-format code, so other targets can use it directly.

## Differences from the RNBO version and the hardware

- Everything listed in [the RNBO version's differences](../rnbo/README.md#differences-from-the-hardware)
  that concerns the sound engine and sequencer.
- A sequencer step sends one MIDI note on. The firmware sends two for each step, one
  from the voice and one from the sequencer; the plugin keeps the sequencer's, which
  carries the MIDI note override.
- The sequencer follows the host's tempo exactly, fractional tempos included. Tempo-synced
  LFOs and the delay use it rounded to whole BPM, as the LXR does.

## Tests

```
cmake --build native/build --target lxr_clap_test && ctest --test-dir native/build
node rnbo/test/run.mjs --native       # engine vs firmware audio, 52 scenarios
node rnbo/test/seqref.mjs --native    # sequencer vs firmware events, 35 scenarios
```

The host test loads `LXR.clap`, programs steps through the step editor, plays with a
host transport (start, a loop, stop) and with the plugin's own clock, and checks the
timing of the MIDI out against the beat, live notes, and that the state survives a save
and load into a second instance. It also checks what a host sees ([above](#what-a-host-sees)):
the descriptor, every parameter's `Module/Param` name, that every remote-controls page names
real parameters and every sound parameter is on one, that each preset names the plugin and
loads, and the license. `--native` makes the firmware comparisons translate
and compile the C++ (with `g++`, or `$CXX`) and run it instead of the JavaScript
translation of the codebox.

The CLAP rates 100 at `--level conformant` in sndstation's `sndstation-clapcheck` (all
eight strict checks, 58 pages, 6 presets). The plugins also pass [clap-validator](https://github.com/free-audio/clap-validator)
(all tests; the skipped ones are for extensions the plugin doesn't have) and the
VST3 SDK's validator (47 of 47 tests).

## On sndstation handhelds

`sndstation/` is LXR as an app for [sndstation](https://github.com/sndstation/sndstation),
the Linux platform for music handhelds: the same `LxrInstrument` as the plugins, with its
own screens on the handheld's display. You play it from the handheld's buttons, it sounds
through the handheld's audio output, and it takes notes from any MIDI input.

The app has six screens, **SEQ**, **STEP**, **SOUND**, **PATTERN**, **PROJECT** and
**ABOUT**, and four panels that open over them: the menu, the Font list, the Load list and
Save as. Each is described below with a picture of it, drawn by the app itself (see
[The pictures](#the-pictures)).

- [Install](#install) · [Buttons on every screen](#buttons-on-every-screen)
- Screens: [SEQ](#seq) · [STEP](#step) · [SOUND](#sound) · [PATTERN](#pattern) ·
  [PROJECT](#project) · [ABOUT](#about)
- Panels: [The menu](#the-menu) · [The Font list](#the-font-list) ·
  [The Load list](#the-load-list) · [Save as and Rename](#save-as-and-rename)
- [Projects and the starter set](#projects-and-the-starter-set) ·
  [Typefaces](#typefaces) · [Building for a handheld](#building-for-a-handheld) ·
  [The pictures](#the-pictures)

### Install

On a handheld with sndstation 0.19.1 or later (the package says so in its Depends), LXR
installs from the launcher alone: **SHOP** → **Toilville** → LXR, A. It then appears in
the launcher's **APPS**, and its updates come through SHOP. The package installs on Ubuntu 22.04 and
later and on Debian bookworm and later, the handhelds' trixie included.

Up to 0.2.0~beta.2 the package and binary were called `lxr-sndstation`. From 0.2.0~beta.3
the binary is `/usr/bin/lxr`, with its files in `/usr/share/lxr/`, and the package
replaces the old name, so a unit that has `lxr-sndstation` takes the new one on its next
update. Settings and sessions were already in `~/.config/lxr/`, so nothing moves.

### Control surfaces

LXR opens no control surface itself. `opsld`, the OPSL control-surface service
(`drivers/opsld` in Toilville/opsl), owns them all: run it, and the surface plugged in is a
second panel while LXR runs. Without it LXR plays from the handheld's own controls and MIDI,
and nothing else changes. Of two apps connected, the newest has the surfaces.
`"surfaces": false` in `~/.config/lxr/settings.json` keeps LXR off them (`"mikro": false`,
its old name, does too). On Linux, access to the units is set up with the service.

#### Maschine Mikro MK2 and Stream Deck +

A Stream Deck +: its 8 keys are the tracks or steps, the dials turn the settings shown on
the strip, and pushing dials 1 to 4 plays, switches to steps, mutes and picks the next one.
Swipe the strip to page, tap it for more settings, hold it to restart.

A Maschine Mikro MK2:

| Control | Voices (pads play) | Steps (after PadMode) |
|---|---|---|
| Pads | 1 to 7, from the bottom left, play the tracks | steps 1 to 16 of the track, from the top left |
| PadMode | to steps | to voices |
| Shift + pad | picks the track without a hit | picks that track |
| Mute + pad | mutes or unmutes | the same |
| Step left, right | | the previous or next 16 steps |
| Play, Restart | start or stop, from the top again | the same |
| Encoder | changes the shown sound setting | the same |
| Nav left, right | the previous or next setting | the same |

The service maps the buttons, from `layouts/lxr/mikro.layout.json` in Toilville/opsl
(OPSL 0.13 gestures). A copy in `~/.config/opsl/lxr/` with other gestures replaces it; one
in `~/.config/lxr/`, where it used to go, is no longer read, and LXR says so at start.

The other buttons work in both, except Step left and right, which in voices mode go to the previous or next pattern. Those that do something glow.

| Control | What it does |
|---|---|
| Rec | while the pattern runs, a hit is written at the playhead |
| Select + pad | picks the track without a hit, as Shift does |
| Solo + pad | hears that track alone; again gives the others back |
| Erase + pad | clears the track (press twice) |
| Erase + Pattern | clears the pattern (press twice) |
| Duplicate, pad, pad | copies the first track over the second |
| Pattern + pad | goes to pattern 1 to 16, from the top left |
| Grid + pad | sets the track's length: pads count 1 to 16 from the top left |
| Grid + encoder | shuffle |
| Main + encoder | tempo |
| Control + encoder | the track's volume |
| Nav + encoder | moves between tracks without a hit |
| Encoder pushed in + turn | coarse steps |
| F1, F2, F3 | the encoder sets Volume, Coarse or Decay (Closed or Open on the hi-hats) |
| View | the next screen |

Scene, Browse, Sampling and Note Repeat do nothing here yet.

#### Launchkey Mini MK4 25

A Novation Launchkey Mini MK4 25 is a panel too, not yet tried with a unit. The pads are the tracks (1 to 7 on the bottom row) or the
steps (1 to 16 from the top left), the keys play the track of their note (C is track 1, up
to F#), and the eight knobs are eight of the selected track's sound settings, named on its
screen.

| Control | Press | Held, a pad | Held, a knob |
|---|---|---|---|
| Shift | to steps, or back | picks the track | the track's volume |
| Play, Record | start or stop, record | Record: clears the track (press twice) | |
| Function | the next screen | mutes | tempo |
| > | | solo | shuffle |
| Pads up, down | previous or next pattern, or 16 steps | pattern (up), length (down) | |
| Knobs up, down | previous or next eight settings | up: copy (first pad, second pad) | up: moves between tracks |

Shift + Play restarts, and Shift + Record clears the pattern (press twice). The service maps
these from `layouts/lxr/launchkey.layout.json`; a copy in `~/.config/opsl/lxr/` with other
gestures replaces it.

### Buttons on every screen

The header names the screens, lit on the one you are on, and shows the transport on the
right: a play triangle (or a stop square), the pattern playing (with `>N` for the one
coming next), a red dot when recording, and the tempo. The footer names the buttons that
do something on that screen, labelled as your handheld prints them; what does not fit on
a narrow panel is left off the end. A short message over the footer says what just
happened, or asks you to press again.

| Buttons | |
|---|---|
| SELECT + Left/Right | the next or previous screen |
| D-pad | the cursor |
| hold A + D-pad | change the value under the cursor: Left/Right by one, Up/Down by a bigger step |
| B + A | back to the default; on SEQ the step is cleared, on PATTERN the pattern |
| START | play and stop |
| X | play the cursor's voice |
| Y | mute or unmute the cursor's track |
| FN, or SELECT then START (a tap) | open [the menu](#the-menu); a tap again closes it, or whichever panel is open |
| hold FN, or SELECT then START | quit, after a second and a half; the project open is saved first |

Pasting, clearing a track or a pattern, and a new session each ask for the same button
again before they happen.

### SEQ

![SEQ: seven tracks of steps, a bar of 16 at a time](../sndstation/docs/shots/lxr-seq.png)

The steps of the seven tracks (Drum 1-3, Snare, Cymbal, Closed hihat, Open hihat), one row
each, a bar of 16 steps at a time. A step that is on is lit in its track's colour,
brighter the louder it is, and the column the sequencer is on is framed. Above the grid
are the cursor's track, the bar shown (1-4 of a track's 64 steps) and the track's length.
Below it is the cursor's step: its velocity, probability and note.

| Buttons | |
|---|---|
| D-pad | Up/Down the track, Left/Right the step |
| A | switch the step on; a tap on a step already on switches it off |
| hold A + D-pad | the step's velocity, and the step on: Left/Right by one, Up/Down by 8 |
| B + A | clear the step: every field back to an empty step's |
| L1/R1 | the previous or next bar |
| L2/R2 | the previous or next pattern; while playing, it starts when this one ends |
| X | play the track's voice |
| Y | mute the track: its tab is dimmed and marked M |

### STEP

![STEP: the cursor's step and its track](../sndstation/docs/shots/lxr-step.png)

Everything about one step, and the track it is on. The title says which track, step and
pattern. The left column is the step:

| Row | |
|---|---|
| Active | on or off (A switches it) |
| Velocity | 0-127 |
| Probability | how often it plays, 0-100% |
| Note | the pitch the voice plays at |
| Flam | a second hit just after the first |
| Shift | micro timing: how late the step is played |
| Lock 1, Lock 2 | a sound parameter the step sets while it plays (a parameter lock), or off |
| Lock 1 value, Lock 2 value | the value it sets |

The right column is the track. **Length** is 1-64 steps, and tracks of different lengths
make polyrhythms. **Euclid length**, **Euclid steps** and **Euclid rotation** are the
Euclid generator, which spreads that many steps as evenly as it can over that length.
Under them, **Copy track**, **Paste track** and **Clear track** work on the cursor's
track in the pattern playing; pasting and clearing ask for A again.

| Buttons | |
|---|---|
| D-pad | Up/Down a row, Left/Right the other column |
| hold A + D-pad | change the row's value |
| A | on Active, switch the step; on Copy, Paste and Clear, do it |
| B + A | the row back to its default |
| L1/R1 | the previous or next step |
| L2/R2 | the previous or next track |

### SOUND

![SOUND: a voice's parameters as knobs](../sndstation/docs/shots/lxr-sound.png)

All 227 sound parameters, as knobs, eight to a page. The top row picks the voice: **D1**,
**D2**, **D3**, **SN**, **CY**, **HH** (the closed and open hihat share it) and **FX**,
the effects bus and the kit. The second row names the voice's pages, for a drum voice
**OSC**, **AEG**, **MOD**, **FM**, **TRANS**, **FILTER**, **LFO** and **MIX**. The knob
under the cursor is framed and its name lit.

| Buttons | |
|---|---|
| D-pad | the knob; Left/Right past the end of a row goes to the next or previous page |
| hold A + D-pad | turn the knob: Left/Right by one, Up/Down by a bigger step |
| B + A | the knob back to its default |
| L1/R1 | the previous or next voice; the cursor's track follows it |
| L2/R2 | the previous or next page |
| X | play the voice; B + X on HH plays the open hihat |

### PATTERN

![PATTERN: the 16 patterns](../sndstation/docs/shots/lxr-pattern.png)

The project's 16 patterns, four by four. The one playing is lit and says *playing*, one
chosen to play next says *next*, one with no steps says *empty*, and the one copied says
*copied*. Chosen while playing, a pattern starts when the one playing ends.

| Buttons | |
|---|---|
| D-pad | the pattern |
| A | play it (next, while playing) |
| L1 | copy it |
| R1 | paste the copied pattern over it; asks for R1 again |
| B + A | clear it; asks for B + A again |

### PROJECT

![PROJECT: the project's settings and its file](../sndstation/docs/shots/lxr-project.png)

The left column is the project's settings, and what to do with it:

| Row | |
|---|---|
| Tempo | in BPM; Up/Down by 10 |
| Shuffle | swing on every other 16th, 0-127 |
| Record | on: notes played from MIDI are written into the pattern playing |
| MIDI note input | how incoming notes are mapped to the voices |
| MIDI out | the sequencer's notes on the MIDI output, for other instruments |
| Load | the project open, by name; A opens [the Load list](#the-load-list) |
| Save as | A names the project and saves it: [Save as](#save-as-and-rename) |
| Save now | A saves the project open, now |
| Font | the typeface drawn in; A opens [the Font list](#the-font-list) |
| New session | A, twice: a new untitled session, with the starter set |

The right column says what the app found and when it last saved. **AUDIO** is the audio
device with its rate and buffer, the share of a core the audio thread takes (and its
worst period), the underruns ALSA has counted, and the MIDI the app started. **SAVED**
says whether changes are waiting to be saved, and the file the project open is saved to.

| Buttons | |
|---|---|
| D-pad | Up/Down a row |
| hold A + D-pad | change a setting |
| A | switch an on/off setting, or do the row |
| B + A | a setting back to its default |

### ABOUT

![ABOUT: the version, this unit and the manual's QR](../sndstation/docs/shots/lxr-about.png)

What this is and what it runs on. **LXR** gives the version (the package's, such as
`0.2.0-1`, in a packaged build), what the sound is, and the license. **THIS UNIT** is the
handheld: the board and SoC from its device tree, the unit's id (the fingerprint the
launcher's ABOUT shows as SOC ID) and the battery, read every five seconds. On a desktop
they read `-`.

The QR code is LXR's page on the Fux Capacity site, <https://fuxcapacity.com/lxr/>,
which is this manual, rebuilt from this section at each release: point a phone's camera
at it to read the manual beside the handheld. The code is made once, in the source (see
[Building for a handheld](#building-for-a-handheld)), and drawn with each module a square
of whole pixels, so a phone reads it from the screen.

ABOUT has no buttons of its own; SELECT + Left/Right leave it.

### The menu

![The menu over SEQ](../sndstation/docs/shots/lxr-menu.png)

A tap on FN, or SELECT then START, opens the menu over any screen: **Return**, **Font**
(the Font list) and **Quit**, which saves the project open and quits. Up/Down move, A does
the row, and B or another tap closes it.

### The Font list

![The Font list, from PROJECT's Font row](../sndstation/docs/shots/lxr-font.png)

Every typeface the app can draw in, from PROJECT's **Font** row or the menu: Atkinson
Hyperlegible first, then every family in the shared user folder (`~/.local/share/fonts`:
copy a `.ttf` or `.otf` file there) and the system's font folders. The highlighted one is
shown in its own face at the bottom. A picks it and B goes back; the list's buttons are on
the panel, and the footer under it is the screen's own. The pick is drawn in at once and
kept in `~/.config/fux-capacity/fonts.json` for every Fux Capacity app; if the family is
gone at the next start, LXR draws in Atkinson. A family wider than Atkinson is drawn
smaller, to fit the screens laid out for it. A JetBrains family is never listed.

### The Load list

![The Load list: the untitled session, your projects and the starter projects](../sndstation/docs/shots/lxr-projects.png)

PROJECT's **Load** row opens it. It lists the untitled session, your projects by name and
the starter projects; the one open is tagged *open* and the starters *starter, read only*.

| Buttons | |
|---|---|
| Up/Down | the project |
| A | open it; the project open is saved first, so nothing is lost |
| B | back, nothing opened |
| X | rename one of your projects, the open one too: the [Rename](#save-as-and-rename) keys |
| Y, twice | delete one of your projects that is not open |

A deleted project is moved into `~/.local/share/lxr/projects/.deleted/`, not erased, so a
mistake can be put back by hand. Starter projects cannot be renamed or deleted.

### Save as and Rename

![Save as: a name typed on the on-screen keys](../sndstation/docs/shots/lxr-save-as.png)

The on-screen keys, from PROJECT's **Save as** or the Load list's X, where the title is
**RENAME** and the project's name. A name is up to 24 characters: capitals, digits, space
and `- + / .`. The line under the name says what will happen, or why the name cannot be
used, such as one already taken.

| Buttons | |
|---|---|
| D-pad | the key |
| A | type the key, or do SPACE, DEL or SAVE |
| B | delete a character; on an empty name, go back |
| Y | a space |
| START | save, or rename |

### Projects and the starter set

Everything (sound, patterns, settings) is kept in a project, one file in the same format
as the plugins' saved state. The project open is saved every 30 seconds when something
has changed, from PROJECT's **Save now**, before another project opens, and on quit, and
it is open again at the next start. Until it has a name it is the untitled session,
`~/.config/lxr/session.lxr`. Save as writes `~/.local/share/lxr/projects/<NAME>.lxr`, and
from then on that file is the one saved.

A new session starts with the starter set, sixteen patterns of our own on the init kit:
house in 1-4 (pattern 1 is the old demo beat), techno in 5-8, breakbeat in 9-12 and
electro in 13-16. The starter projects in the Load list are read only: **STARTER SET**
(all sixteen, 120 BPM), **HOUSE** (124), **TECHNO** (132), **BREAKBEAT** (136) and
**ELECTRO** (124), each style's four patterns in 1-4. Opening one saves a copy as your
own (MY HOUSE, then MY HOUSE 2, ...), and the copy is what is open.

`lxr --session FILE` plays and saves another file; `lxr --new` starts from the init kit
and the starter set. The sequencer runs on its own clock, and both of the plugins'
outputs, Main and Aux, are mixed into the handheld's one stereo output.

### Typefaces

The app's typefaces are Fux Capacity's: Atkinson Hyperlegible Next, regular and ExtraBold,
and Atkinson Hyperlegible Mono for values (`sndstation/fonts/`, under the SIL Open Font
License). They are named for every face the platform draws with, and the app does not
start without those files rather than draw in another face. The Font list and its search
are fux-capacity/fux-fonts, copied in `sndstation/third_party/fux-fonts/`.

### Building for a handheld

```
cmake -S sndstation -B sndstation/build -DSNDSTATION_DIR=/path/to/sndstation
cmake --build sndstation/build --parallel
ctest --test-dir sndstation/build
./sndstation/build/lxr
```

`SNDSTATION_DIR` is a sndstation checkout with its submodules; the platform is built
from it alongside, as every sndstation app is. It builds on Linux (the handhelds, arm64)
and on macOS for development. `cmake --install` puts `bin/lxr`, its launcher entry
`share/sndstation/apps/lxr.json` and its typefaces in `share/lxr/fonts/`.

`sndstation/packaging/make-deb.sh --sndstation-dir /path/to/sndstation` builds, tests and
writes `sndstation/dist/toilville-sndstation-lxr_<version>_arm64.deb`. Run it where
sndstation's own releases are built, arm64 Ubuntu 22.04. The version ABOUT shows is the
package's.

The manual's address is `LXR_MANUAL_URL` in `sndstation/CMakeLists.txt`, the one place it
is written. After changing it, run `sndstation/tools/about-qr.py` (it needs `qrencode`) to
write `sndstation/src/AboutQr.hpp`, the QR's modules. The `lxr-about-qr` test stops when
the two differ, or when the header is not a QR's shape.

The tests drive the app without a screen or a device: the engine bridge (commands, the
view, saving, a session's round trip, every sound parameter on a page), the buttons
through to the instrument, projects (save, load, rename, delete, the starter set), every
screen drawn headless (`lxr --shots DIR`), the refusal to start without its typefaces,
the ABOUT QR, that no surface driver or device name is in `sndstation/`, the app against a
stand-in for `opsld` (`lxr-link`), and this manual (`lxr-docs`, below). With an opsl
checkout, `-DLXR_OPSL_DIR=...` adds `lxr-opsld-e2e`: the real service with fake surfaces,
a pad turning a step.

### The pictures

The pictures here are `sndstation/docs/shots/lxr-<screen>.png`, written by
`sndstation/tools/docs-shots.sh [BUILD_DIR]` from a build's `lxr --shots` with a fresh
home folder, so they show a new session with the starter set and nobody's projects or
fonts. They are made on Linux arm64, as the package is, so the Font list shows what a
handheld has. The `lxr-docs` test stops when a screen the app draws has no picture, a
picture is not shown in this section, or two screens share a heading.

## License

GPL-3.0, like the rest of this repository. The plugins are built with clap-wrapper and
CLAP (MIT) and the VST3 SDK (MIT since version 3.8). "LXR" and "Erica Synths" are
trademarks of Erica Synths; see the [repository README](../README.md#licence-trademarks-and-hardware).
