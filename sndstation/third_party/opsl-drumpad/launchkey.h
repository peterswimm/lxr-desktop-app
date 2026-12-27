// The Launchkey Mini MK4 25 as a drum machine's panel: the behaviour in
// drumpad.h.
// SPDX-License-Identifier: Unlicense
#pragma once

#include "drumpad.h"
#include "launchkey_unit.h"

namespace opsl::drumpad {

class LaunchkeyController : public PadController {
public:
    explicit LaunchkeyController(DrumHost& host);
    const char* name() const override { return "Launchkey Mini MK4 25"; }
    void feed(const uint8_t* data, size_t size) override;  // the DAW port's MIDI
    std::vector<Report> dark() const override { return launchkey::leave(); }

private:
    int number(int pad) const override;
    std::vector<Report> draw(const View& view) override;
    void reset() override;

    // with the mutex held
    launchkey::Decoder m_decoder;
    bool m_enter = true, m_stale = false, m_selectPads = false, m_selectKnobs = false;
    // the app thread's alone
    launchkey::Display m_display;
    std::string m_hintShown;
};

}  // namespace opsl::drumpad
