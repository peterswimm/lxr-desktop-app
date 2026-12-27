// A Maschine Mikro MK2 as a drum machine's panel: the same behaviour in every
// app that uses it.
//
// An app implements DrumHost, then:
//
//     opsl::drumpad::Device mikro(host);
//     mikro.start();              // finds the unit, and finds it again after a replug
//     ... every frame: mikro.poll();
//     mikro.stop();               // darkens the unit
//
// Behaviour:
//                    voices (default)              steps
//     pads           play voices, 1 bottom left    steps 1-16 of the voice, 1 top left
//     PadMode        to steps                      to voices
//     Shift + pad    select without playing        select that voice
//     Mute + pad     mute / unmute                 mute / unmute that voice
//     StepLeft/Right -                             previous / next 16 steps
//     Play, Restart  start-stop, restart           same
//     encoder        the selected voice's parameter
//     NavLeft/Right  previous / next parameter
//     Group          next voice bank, where the app has more than one
//
// Threads: DrumHost::trigger is called on the device's reader thread, as soon
// as the pad is hit, and must be safe there. Every other call to the host comes
// from poll(), on the app's own thread.
//
// Build: CMakeLists.txt (target opsl_drumpad; C++17, hidraw on Linux, IOKit on
// macOS). Linux needs access to the hidraw node: 70-maschine-mikro.rules.
// Do not run another program that reads the same unit at the same time.
//
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "mikro_surface.h"

namespace opsl::drumpad {

struct Param {
    std::string name;
    std::string value;
};

// The drum machine, as the panel sees it. Voices, steps and parameters count
// from 0, within the current bank.
struct DrumHost {
    virtual ~DrumHost() = default;
    virtual std::string title() = 0;
    virtual int voices() = 0;
    virtual std::string voiceName(int voice) = 0;
    virtual void trigger(int voice) = 0;  // reader thread
    virtual int steps(int voice) = 0;
    virtual bool step(int voice, int step) = 0;
    virtual void setStep(int voice, int step, bool on) = 0;
    virtual int playhead(int) { return -1; }
    virtual bool playing() = 0;
    virtual void setPlaying(bool on) = 0;
    virtual void restart() = 0;
    virtual bool muted(int voice) = 0;
    virtual void setMuted(int voice, bool on) = 0;
    virtual int banks() { return 1; }
    virtual int bank() { return 0; }
    virtual void setBank(int) {}
    virtual int params(int voice) = 0;
    virtual Param param(int voice, int param) = 0;
    virtual void nudge(int voice, int param, int delta) = 0;
};

using Report = std::vector<uint8_t>;  // its first byte is the report id

// The behaviour, with no I/O.
class Controller {
public:
    explicit Controller(DrumHost& host) : m_host(host) {}

    // One input report, from the reader thread.
    void feed(const uint8_t* data, size_t size);
    // App thread: apply what the panel asked for, then return the reports that
    // bring the unit's lights and screen up to date (only those that changed).
    std::vector<Report> poll();
    // A unit was plugged in: nothing is held, everything needs sending.
    void attached();
    // The reports that turn every light and the screen off.
    static std::vector<Report> dark();

private:
    struct Action {
        enum Kind { Mute, Toggle, Page, Play, Restart, Nudge, Param, Bank } kind;
        int voice = 0, value = 0;
    };

    void pad(int index);
    void button(int button, bool down);

    DrumHost& m_host;
    std::mutex m_mutex;  // everything below
    std::vector<Action> m_actions;
    bool m_steps = false, m_shift = false, m_mute = false;
    int m_selected = 0, m_page = 0, m_param = 0, m_voices = 0;
    bool m_padDown[mikro::kPads] = {};
    bool m_buttonDown[mikro::kButtons] = {};
    int m_encoder = -1;
    Report m_lights;
    std::vector<Report> m_screen;
};

// The unit itself: finds it, reads it, writes it, and survives replugs.
class Device {
public:
    explicit Device(DrumHost& host);
    ~Device();
    void start();
    void stop();
    bool connected() const;
    void poll();

private:
    struct Impl;
    Controller m_controller;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace opsl::drumpad
