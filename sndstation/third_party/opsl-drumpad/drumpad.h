// A Maschine Mikro MK2 or a Stream Deck + as a drum machine's panel: the same
// behaviour in every app that uses it.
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
//     StepLeft/Right previous / next pattern       previous / next 16 steps
//     Play, Restart  start-stop, restart           same
//     Rec            while playing, a hit is written at the playhead
//     encoder        the selected voice's parameter; pushed in: coarse
//     NavLeft/Right  previous / next parameter
//     F1, F2, F3     jump to a favourite parameter
//     Group          next voice bank, where the app has more than one
//     View           the app's next view
//
// Held, with a pad (the pads are then the voices, 1 bottom left):
//     Shift, Select  select without playing
//     Mute, Solo     mute / solo that voice
//     Erase          clear its steps; with Pattern, clear the whole pattern
//     Duplicate      first pad: from, second pad: to
// Held, with a pad (the pads then count 1-16 from the top left):
//     Pattern        switch pattern
//     Grid           set the pattern's length; with the encoder, swing
//     Scene          load a saved kit
// Held, with the encoder: Main tempo, Control the voice's level, Nav the voice.
//
// Erase and Scene ask for the same press again within two seconds. What an app
// cannot do (DrumHost::features) is left unlit and the button does nothing.
//
// The Stream Deck + has 8 keys, so voices and steps come in pages of 8:
//                    voices (default)              steps
//     keys           play and select a voice       steps of the voice, 1 top left
//     push dial 1    start / stop
//     push dial 2    to steps / to voices
//     push dial 3    mute / unmute the selected voice
//     push dial 4    select the next voice, without playing it
//     turn a dial    one of the selected voice's parameters, as the strip shows
//     swipe strip    previous / next page; past the last voices, the next bank
//     tap strip      next four parameters
//     hold strip     restart
//
// drumpad_c.h is the same for programs that are not C++.
//
// Threads: DrumHost::trigger and wake are called on the device's reader thread, as soon
// as the pad is hit, and must be safe there. Every other call to the host comes
// from poll(), on the app's own thread.
//
// Build: CMakeLists.txt (target opsl_drumpad; C++17, hidraw on Linux, IOKit on
// macOS). Linux needs access to the hidraw node: 70-maschine-mikro.rules
// (both units).
// Do not run another program that reads the same unit at the same time.
//
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "deck_surface.h"
#include "mikro_surface.h"

namespace opsl::drumpad {

struct Param {
    std::string name;
    std::string value;
};

// What a DrumHost can do beyond the required calls.
enum Feature : unsigned {
    kCanErase = 1u << 0,       // clearVoice
    kCanClearAll = 1u << 1,    // clearPattern
    kCanCopy = 1u << 2,        // copyVoice
    kCanPatterns = 1u << 3,    // patterns, pattern, setPattern
    kCanLength = 1u << 4,      // setLength
    kCanSwing = 1u << 5,       // nudgeSwing
    kCanTempo = 1u << 6,       // nudgeTempo
    kCanLevel = 1u << 7,       // nudgeLevel
    kCanFavourites = 1u << 8,  // favourite
    kCanViews = 1u << 9,       // nextView
    kCanKits = 1u << 10,       // kits, loadKit
    kOwnSolo = 1u << 11,       // toggleSolo, soloed: else done with setMuted
};

// The drum machine, as the panel sees it. Voices, steps and parameters count
// from 0, within the current bank.
struct DrumHost {
    virtual ~DrumHost() = default;
    virtual std::string title() = 0;
    virtual int voices() = 0;
    virtual std::string voiceName(int voice) = 0;
    virtual void trigger(int voice) = 0;  // reader thread
    // Reader thread: the panel was used, or a unit arrived. An app that only
    // runs its loop when something happens asks for a turn here.
    virtual void wake() {}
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

    // Optional: each is called only when features() says so. A nudge returns
    // what to show, "121 BPM".
    virtual unsigned features() { return 0; }
    virtual void clearVoice(int) {}
    virtual void clearPattern() {}
    virtual void copyVoice(int /*from*/, int /*to*/) {}
    virtual int patterns() { return 1; }
    virtual int pattern() { return 0; }
    virtual void setPattern(int) {}
    virtual void setLength(int /*voice*/, int /*steps*/) {}
    virtual std::string nudgeSwing(int) { return {}; }
    virtual std::string nudgeTempo(int) { return {}; }
    virtual std::string nudgeLevel(int /*voice*/, int) { return {}; }
    virtual int favourite(int /*voice*/, int /*slot*/) { return -1; }  // a param
    virtual void nextView() {}
    virtual int kits() { return 0; }
    virtual void loadKit(int) {}
    virtual void toggleSolo(int) {}
    virtual bool soloed(int) { return false; }
};

using Report = std::vector<uint8_t>;  // its first byte is the report id

// One kind of unit's behaviour, with no I/O.
class Panel {
public:
    virtual ~Panel() = default;
    virtual int vendorId() const = 0;
    virtual int productId() const = 0;
    virtual const char* name() const = 0;
    // One input report, from the reader thread.
    virtual void feed(const uint8_t* data, size_t size) = 0;
    // App thread: apply what the panel asked for, then return the reports that
    // bring the unit's lights and screen up to date (only those that changed).
    virtual std::vector<Report> poll() = 0;
    // A unit was plugged in: nothing is held, everything needs sending.
    virtual void attached() = 0;
    // The reports that turn every light and the screen off.
    virtual std::vector<Report> dark() const = 0;
    // Held around DrumHost::trigger, so that two units never call it at once.
    void shareTriggers(std::mutex* m) { m_triggers = m; }

protected:
    void hit(DrumHost& host, int voice) {
        std::unique_lock<std::mutex> lock;
        if (m_triggers) lock = std::unique_lock<std::mutex>(*m_triggers);
        host.trigger(voice);
    }

private:
    std::mutex* m_triggers = nullptr;
};

// The Maschine Mikro MK2.
class Controller : public Panel {
public:
    explicit Controller(DrumHost& host);
    // Seconds, for the confirmations; a test replaces it.
    void setClock(std::function<double()> now) { m_now = std::move(now); }
    int vendorId() const override { return mikro::kVendorId; }
    int productId() const override { return mikro::kProductId; }
    const char* name() const override { return "Maschine Mikro MK2"; }
    void feed(const uint8_t* data, size_t size) override;
    std::vector<Report> poll() override;
    void attached() override;
    std::vector<Report> dark() const override;

private:
    struct Action {
        enum Kind {
            Mute, Solo, Toggle, Record, Page, Play, Restart, Nudge, Param, Bank, Pattern, PatternStep,
            Length, Swing, Tempo, Level, Favourite, View, Kit, Erase, ClearAll, Copy
        } kind;
        int voice = 0, value = 0;
    };
    // What a held button makes of the pads and the encoder.
    enum class Held { None, Select, Mute, Solo, Erase, Duplicate, Pattern, Grid, Scene };

    void pad(int index);
    void button(int button, bool down);
    void turn(int delta);
    Held held() const;          // with the mutex held
    bool can(unsigned f) const { return (m_features & f) != 0; }
    void apply(const Action& a);
    bool confirmed(const Action& a, const std::string& what);
    void unsolo();

    DrumHost& m_host;
    std::mutex m_mutex;  // everything below
    std::vector<Action> m_actions;
    bool m_steps = false, m_rec = false;
    bool m_changed = false;  // a pad or button since the last report
    int m_selected = 0, m_page = 0, m_param = 0, m_voices = 0;
    int m_copyFrom = -1;
    unsigned m_features = 0;
    bool m_padDown[mikro::kPads] = {};
    bool m_buttonDown[mikro::kButtons] = {};
    int m_encoder = -1;
    // the app thread's alone
    std::function<double()> m_now;
    std::string m_readout, m_prompt;
    Action m_pending{Action::Play};
    double m_deadline = 0;
    int m_solo = -1;
    std::vector<bool> m_mutedBefore;
    Report m_lights;
    std::vector<Report> m_screen;
};

// The Stream Deck +.
class DeckController : public Panel {
public:
    explicit DeckController(DrumHost& host) : m_host(host) {}
    int vendorId() const override { return deck::kVendorId; }
    int productId() const override { return deck::kProductId; }
    const char* name() const override { return "Stream Deck +"; }
    void feed(const uint8_t* data, size_t size) override;
    std::vector<Report> poll() override;
    void attached() override;
    std::vector<Report> dark() const override;

private:
    struct Action {
        enum Kind { Toggle, Page, Play, Restart, Mute, NextVoice, ParamPage, Nudge } kind;
        int voice = 0, value = 0, param = 0;
    };

    DrumHost& m_host;
    std::mutex m_mutex;  // everything below
    std::vector<Action> m_actions;
    bool m_steps = false, m_changed = false;
    int m_selected = 0, m_voicePage = 0, m_stepPage = 0, m_paramPage = 0, m_voices = 0;
    bool m_keyDown[deck::kKeys] = {};
    bool m_pushDown[deck::kDials] = {};
    // What each key and each dial's part of the strip shows, as last sent.
    std::string m_keyShown[deck::kKeys], m_zoneShown[deck::kDials];
};

// The units themselves: finds them, reads them, writes them, and survives replugs.
class Device {
public:
    explicit Device(DrumHost& host);
    ~Device();
    void start();
    void stop();
    bool connected() const;
    void poll();
    Controller& controller() { return m_controller; }
    DeckController& deck() { return m_deck; }

private:
    struct Impl;
    std::mutex m_triggers;
    Controller m_controller;
    DeckController m_deck;
    std::unique_ptr<Impl> m_impl, m_deckImpl;
};

}  // namespace opsl::drumpad
