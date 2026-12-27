// What a synth implements to have a panel: the interface alone, with no device
// in it. launchkey_synth.h puts a unit behind it here; ../link/opsl_link.h puts
// the control-surface service behind it.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cstdint>
#include <string>

namespace opsl::launchkey {

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator!=(const Rgb& o) const { return r != o.r || g != o.g || b != o.b; }
};

struct Knob {
    std::string name;  // empty: the knob has nothing on this page
    std::string value;
};

struct Pad {
    std::string label;          // shown when the pad is pressed
    Rgb colour{0, 90, 127};     // 0 to 127 a channel
    bool lit = false;           // there is something here: the colour, dim
    bool selected = false;      // the one in use: the colour, full
};

// Pads count from the top left: 0-7 the top row, 8-15 the bottom.
constexpr int kTopRow = 0, kBottomRow = 8;

// The synth, as the panel sees it. Pages and banks count from 0. All but wake()
// are called from LaunchkeySynth::poll().
struct SynthHost {
    virtual ~SynthHost() = default;
    virtual std::string title() = 0;  // over the pop-ups: the synth, part or genre

    virtual int pages() = 0;  // knob pages
    virtual std::string pageName(int page) = 0;
    virtual Knob knob(int page, int knob) = 0;  // knob 0-7
    // `steps` detents, clockwise positive. knob() must give the new value as
    // soon as this returns.
    virtual void nudge(int page, int knob, int steps) = 0;

    // The panel holds which page of pads is shown; a row that does not page
    // ignores it.
    virtual int padPages() { return 1; }
    virtual Pad pad(int /*page*/, int /*pad*/) { return {}; }
    virtual void press(int /*page*/, int /*pad*/) {}

    virtual int banks() { return 1; }  // more than one lights >
    virtual void nextBank() {}

    // Reader thread: the unit was used, or has arrived. Ask for a poll().
    virtual void wake() {}
};

}  // namespace opsl::launchkey
