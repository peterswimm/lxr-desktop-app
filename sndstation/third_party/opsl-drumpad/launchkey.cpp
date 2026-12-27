// The behaviour described in drumpad.h on a Launchkey Mini MK4 25.
// SPDX-License-Identifier: Unlicense
#include "launchkey.h"

#include <algorithm>

#include "launchkey_layout.h"

namespace opsl::drumpad {

using namespace launchkey;

namespace {

ControlNames controls() {
    ControlNames names;
    names.buttons.assign(std::begin(kButtonNames), std::end(kButtonNames));
    names.encoders.assign(std::begin(kKnobNames), std::end(kKnobNames));
    return names;
}

constexpr int kDim = 14;  // a button that does something

}  // namespace

LaunchkeyController::LaunchkeyController(DrumHost& host)
    : PadController(host, controls(), launchkey::kDefaultLayout, kKnobs) {}

// Steps, patterns and kits read from the top left: the top row is 1-8.
int LaunchkeyController::number(int pad) const { return pad < kKnobs ? pad + kKnobs : pad - kKnobs; }

void LaunchkeyController::feed(const uint8_t* data, size_t size) {
    std::vector<int> hits;
    bool used = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const Event& e : m_decoder.feed(data, size)) {
            switch (e.type) {
                case Event::kPad: strike(e.index, hits); break;
                case Event::kKey:
                    if (e.value) key(e.index % 12, hits);
                    break;
                case Event::kButton: press(e.index, e.value != 0); break;
                case Event::kKnob: turn(e.index, e.value); break;
                case Event::kPadMode:
                case Event::kKnobMode:
                    // The unit changed by itself, Shift and a pad being its own
                    // way to: what is held was used, and its own modes come back.
                    consume();
                    m_stale = true;
                    if (e.type == Event::kPadMode && e.value != kPadModeDaw) m_selectPads = true;
                    if (e.type == Event::kKnobMode && e.value != kKnobModeRelative) m_selectKnobs = true;
                    break;
            }
        }
        used = woken();
    }
    for (int voice : hits) hit(m_host, voice);
    if (used) m_host.wake();
}

void LaunchkeyController::reset() {
    m_decoder.reset();
    m_enter = true;
    m_selectPads = m_selectKnobs = false;
}

std::vector<Report> LaunchkeyController::draw(const View& v) {
    std::vector<Report> out;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_enter) {
            out = enter(true);
            m_display.forget();
            m_hintShown.clear();
        } else {
            if (m_selectPads) out.push_back(selectPads());
            if (m_selectKnobs) out.push_back(selectKnobs());
            if (m_stale) m_display.forget();
        }
        m_enter = m_stale = m_selectPads = m_selectKnobs = false;
    }

    static constexpr Rgb kColours[] = {
        {0, 0, 0},                      // kOff
        {0, 20, 40},                    // kVoice
        {0, 90, kLightMax},             // kSelected
        {40, 0, 0},                     // kMuted
        {6, 6, 6},                      // kStepOff
        {kLightMax, 60, 0},             // kStepOn
        {kLightMax, kLightMax, kLightMax},  // kHead
    };
    Frame frame;
    for (int p = 0; p < kPads; ++p) frame.pads[p] = kColours[v.pads[p]];
    for (int b = 0; b < kButtons; ++b)
        frame.buttons[b] = v.buttons[size_t(b)] == 0 ? 0 : v.buttons[size_t(b)] == 1 ? kDim : kLightMax;

    const std::string voice = v.voices ? m_host.voiceName(v.selected) : m_host.title();
    frame.title = voice;
    if (v.steps && v.voices)
        frame.title = "STEPS " + std::to_string(v.page * kPads + 1) + "-" +
                      std::to_string(std::min(v.length, (v.page + 1) * kPads)) + " " + voice;
    else if (v.voices && m_host.muted(v.selected))
        frame.title += " MUTE";
    if (v.rec) frame.title += " REC";
    const int params = v.voices ? m_host.params(v.selected) : 0;
    const int first = v.param / kKnobs * kKnobs;
    for (int k = 0; k < kKnobs && first + k < params; ++k) frame.names[k] = m_host.param(v.selected, first + k).name;
    const std::vector<Report> shown = m_display.show(frame);
    out.insert(out.end(), shown.begin(), shown.end());

    // The pop-up: a question to answer, else what a knob just did, else what a
    // held button will do.
    std::string hint;
    if (!v.prompt.empty()) hint = v.prompt + '\n' + v.hint;
    else if (!v.hint.empty()) hint = v.hint + '\n' + v.hintValue;
    std::vector<Report> popup;
    if (!v.prompt.empty()) {
        if (hint != m_hintShown)
            popup = m_display.popup(v.hint.empty() ? voice : v.hint, v.prompt, "PRESS AGAIN");
    } else if (!v.turned.empty()) {
        popup = m_display.popup(voice, v.turned, v.turnedValue);
    } else if (hint != m_hintShown) {
        popup = hint.empty() ? m_display.closePopup() : m_display.popup(voice, v.hint, v.hintValue);
    }
    m_hintShown = hint;
    out.insert(out.end(), popup.begin(), popup.end());
    return out;
}

}  // namespace opsl::drumpad
