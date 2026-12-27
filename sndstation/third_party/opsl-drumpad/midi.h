// A MIDI unit on a port found by name: CoreMIDI on macOS (midi_mac.cpp), ALSA's
// rawmidi device nodes on Linux (midi_linux.cpp, no libasound). It is found
// again after a replug.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "panel.h"

namespace opsl::drumpad {

struct PortName {
    std::vector<std::string> unit;  // words the port's name has, whatever their case
    std::string port;               // and the word that tells this port from the unit's others
    // Linux names a port only if the unit does; else the port is this one of two.
    int index = 0;
};

class MidiUnit {
public:
    MidiUnit(Panel& panel, PortName name);
    ~MidiUnit();
    void start();
    void stop();  // sends the panel's dark() first
    bool connected() const;
    void poll();  // app thread: writes what the panel's poll() returns

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

// Whether `text` has `word` in it, whatever their case.
bool portHas(const std::string& text, const std::string& word);

}  // namespace opsl::drumpad
