// launchkey_unit.h.
// SPDX-License-Identifier: Unlicense
#include "launchkey_unit.h"

#include <algorithm>
#include <cctype>

namespace opsl::launchkey {

namespace {

// Channels count from 1, as the guide and the surface file do.
Report message(int status, int channel, int a, int b) {
    return {uint8_t(status | (channel - 1)), uint8_t(a), uint8_t(b)};
}
Report control(int channel, int number, int value) { return message(0xb0, channel, number, value); }

Report sysex(std::initializer_list<int> body) {
    Report r;
    for (const int b : kSysexHeader) r.push_back(uint8_t(b));
    for (const int b : body) r.push_back(uint8_t(b));
    r.push_back(0xf7);
    return r;
}

Report configure(int target, int config) { return sysex({kConfigureDisplay, target, config}); }

// The screen takes printable ASCII; a byte above 127 would end the message.
Report text(int target, int field, const std::string& s) {
    Report r = sysex({kSetText, target, field});
    r.pop_back();
    for (const char c : s) r.push_back(c >= 32 && c <= 126 ? uint8_t(c) : uint8_t('?'));
    r.push_back(0xf7);
    return r;
}

Report padColour(int pad, Rgb c) {
    return sysex({kPadColour, kPadColourType, kPadNotes[pad], c.r & 127, c.g & 127, c.b & 127});
}

Report buttonLight(int button, int level) {
    return control(kBrightnessChannel, kButtonNumbers[button], level & 127);
}

}  // namespace

std::vector<Event> Decoder::feed(const uint8_t* data, size_t size) {
    std::vector<Event> out;
    for (size_t i = 0; i < size; ++i) {
        const int byte = data[i];
        if (byte >= 0xf8) continue;  // real time, anywhere
        if (byte & 0x80) {
            m_sysex = byte == 0xf0;
            m_status = byte < 0xf0 ? byte : 0;
            m_have = 0;
            continue;
        }
        if (m_sysex || !m_status) continue;
        m_data[m_have++] = byte;
        const int kind = m_status & 0xf0, channel = (m_status & 0x0f) + 1;
        if (m_have < (kind == 0xc0 || kind == 0xd0 ? 1 : 2)) continue;
        m_have = 0;  // running status: the next data byte starts another
        const int a = m_data[0], b = m_data[1];
        if (kind == 0x90 || kind == 0x80) {
            // Channel 16 is DAW mode's own switch, 10 the drum layout's pads.
            if (channel == 16 || channel == 10) continue;
            const int velocity = kind == 0x80 ? 0 : b;
            const int* pad = std::find(kPadNotes, kPadNotes + kPads, a);
            if (channel == kPadChannel && pad != kPadNotes + kPads) {
                if (velocity) out.push_back({Event::kPad, int(pad - kPadNotes), velocity});
            } else {
                out.push_back({Event::kKey, a, velocity});
            }
        } else if (kind == 0xb0) {
            if (channel == kKnobChannel && a >= kKnobFirst && a < kKnobFirst + kKnobs) {
                if (b != kKnobPivot) out.push_back({Event::kKnob, a - kKnobFirst, b - kKnobPivot});
                continue;
            }
            if (channel == kModeChannel && a == kPadModeControl) {
                out.push_back({Event::kPadMode, 0, b});
                continue;
            }
            if (channel == kModeChannel && a == kKnobModeControl) {
                out.push_back({Event::kKnobMode, 0, b});
                continue;
            }
            // Channel 15 is knob touch. On the mode channel these numbers are the
            // unit's settings, all but Shift.
            if (channel == 15 || (channel == kModeChannel && a != kButtonNumbers[kShift])) continue;
            const int* button = std::find(kButtonNumbers, kButtonNumbers + kButtons, a);
            if (button != kButtonNumbers + kButtons)
                out.push_back({Event::kButton, int(button - kButtonNumbers), b > 0});
        }
    }
    return out;
}

void Decoder::reset() {
    m_status = m_have = 0;
    m_sysex = false;
}

drumpad::PortName dawPort() { return {{"Launchkey", "Mini", "MK4"}, "DAW", 1}; }

Report selectPads() { return control(kModeChannel, kPadModeControl, kPadModeDaw); }
Report selectKnobs() { return control(kModeChannel, kKnobModeControl, kKnobModeRelative); }

std::vector<Report> enter(bool redirectKeys) {
    std::vector<Report> out{message(0x90, kDawModeChannel, kDawModeNote, 127), selectPads(), selectKnobs(),
                            control(kModeChannel, kRedirectControl, redirectKeys ? 1 : 0)};
    // The unit's own pop-up for a turned knob would show a bare number.
    for (int k = 0; k < kKnobs; ++k) out.push_back(configure(kKnobTarget + k, kArrangeValue));
    return out;
}

std::vector<Report> Display::show(const Frame& frame) {
    std::vector<Report> out;
    for (int p = 0; p < kPads; ++p)
        if (m_fresh || frame.pads[p] != m_shown.pads[p]) out.push_back(padColour(p, frame.pads[p]));
    for (int b = 0; b < kButtons; ++b)
        if (m_fresh || frame.buttons[b] != m_shown.buttons[b]) out.push_back(buttonLight(b, frame.buttons[b]));
    if (m_fresh) out.push_back(configure(kStationary, kArrangeNames));
    if (m_fresh || frame.title != m_shown.title) out.push_back(text(kStationary, 0, frame.title));
    for (int k = 0; k < kKnobs; ++k)
        if (m_fresh || frame.names[k] != m_shown.names[k]) out.push_back(text(kStationary, k + 1, frame.names[k]));
    m_shown = frame;
    m_fresh = false;
    return out;
}

std::vector<Report> Display::popup(const std::string& title, const std::string& name,
                                   const std::string& value) const {
    return {configure(kTemporary, kArrangePopup), text(kTemporary, 0, title), text(kTemporary, 1, name),
            text(kTemporary, 2, value), configure(kTemporary, kDisplayTrigger)};
}

std::vector<Report> Display::closePopup() const { return {configure(kTemporary, kDisplayCancel)}; }

std::vector<Report> leave() {
    std::vector<Report> out;
    for (int p = 0; p < kPads; ++p) out.push_back(padColour(p, {}));
    for (int b = 0; b < kButtons; ++b) out.push_back(buttonLight(b, 0));
    out.push_back(configure(kTemporary, kDisplayCancel));
    out.push_back(configure(kStationary, kDisplayCancel));
    for (int k = 0; k < kKnobs; ++k) out.push_back(configure(kKnobTarget + k, kAutoDisplay | kArrangeValue));
    out.push_back(control(kModeChannel, kRedirectControl, 0));
    out.push_back(message(0x90, kDawModeChannel, kDawModeNote, 0));
    return out;
}

}  // namespace opsl::launchkey
