// The Novation Launchkey Mini MK4 25 itself, with no behaviour: its DAW port's
// messages read into events, and its pads, button lights and screen written.
// Every panel for this unit uses it. From Novation's Programmer's Reference
// Guide 3.0; not tried with a unit. The numbers come from
// examples/novation-launchkey-mini-mk4-25.surface.json.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <string>
#include <vector>

#include "launchkey_surface.h"
#include "midi.h"
#include "panel.h"

namespace opsl::launchkey {

using drumpad::Report;

struct Event {
    enum Type {
        kPad,       // index 0-15: 0-7 the bottom row, 8-15 the top, left first; value: velocity
        kKey,       // index: the note; value: velocity, 0 when let go
        kButton,    // index: a Button; value: 1 pressed, 0 let go
        kKnob,      // index 0-7; value: steps, clockwise positive
        kPadMode,   // value: the pad mode the unit now has
        kKnobMode,  // value: the encoder mode the unit now has
    };
    Type type;
    int index = 0, value = 0;
};

// MIDI bytes, as they come: a message may be split between calls.
class Decoder {
public:
    std::vector<Event> feed(const uint8_t* data, size_t size);
    void reset();

private:
    int m_status = 0, m_have = 0;
    int m_data[2] = {};
    bool m_sysex = false;
};

// The DAW port, to open with MidiUnit.
drumpad::PortName dawPort();

// To DAW mode: pads in the DAW layout, knobs relative. With `redirectKeys` the
// keys play on the DAW port instead of the MIDI port.
std::vector<Report> enter(bool redirectKeys);
// The pads and the knobs put back to the modes enter() chose.
Report selectPads();
Report selectKnobs();

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator!=(const Rgb& o) const { return r != o.r || g != o.g || b != o.b; }
};

// What the unit shows and keeps showing.
struct Frame {
    Rgb pads[kPads];             // as Event's index counts them
    int buttons[kButtons] = {};  // brightness, 0 to kLightMax
    std::string title;
    std::string names[kKnobs];  // one a knob
};

// Remembers what was sent, and sends only what changed.
class Display {
public:
    std::vector<Report> show(const Frame& frame);
    // A temporary display over the frame, three lines; it goes by itself.
    std::vector<Report> popup(const std::string& title, const std::string& name,
                              const std::string& value) const;
    std::vector<Report> closePopup() const;
    void forget() { m_fresh = true; }  // send everything again

private:
    Frame m_shown;
    bool m_fresh = true;
};

// Everything dark, the screen given back, and out of DAW mode.
std::vector<Report> leave();

}  // namespace opsl::launchkey
