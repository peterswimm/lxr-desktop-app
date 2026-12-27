// A Maschine Mikro MK2, a Stream Deck + or a Launchkey Mini MK4 25 as a drum
// machine's panel: the same behaviour in every app that uses it.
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
// The Launchkey Mini MK4 25 (launchkey.h; not tried with a unit). The bottom
// pads are voices 1-8 and the top 9-16; counted 1-16, as steps and patterns
// are, the top row is 1-8. A key plays the voice of its note: C is voice 1, up
// to B, voice 12. The eight knobs are eight of the selected voice's parameters,
// named on the screen.
//                    press               held, a pad      held, a knob
//     Shift          to steps / voices   select           voice level
//     Play, Record   start-stop, record  Record: erase    -
//     Function       next view           mute             tempo
//     >              next bank           solo             swing
//     Pads up/down   previous / next 16  pattern / length
//                    steps or pattern
//     Knobs up/down  previous / next 8   copy voice /
//                    parameters          saved kit
//     Shift+Play     restart
//     Shift+Record   clear the pattern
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
// Build: CMakeLists.txt (target opsl_drumpad; C++17; hidraw and rawmidi on
// Linux, IOKit and CoreMIDI on macOS). Linux needs access to the hidraw node,
// 70-maschine-mikro.rules (Mikro and deck), and to /dev/snd (Launchkey).
// Do not run another program that reads the same unit at the same time.
//
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "deck_surface.h"
#include "layout.h"
#include "mikro_surface.h"
#include "panel.h"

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

    // An app's own actions, for its layout to map: any name the list above
    // drumpad's does not take. `value` is the pad (0 bottom left) for
    // hold_pad, the detents for hold_turn, else the gesture's value. What act
    // returns is shown under a held button.
    virtual bool handles(const std::string& /*action*/) { return false; }
    virtual std::string act(const std::string& /*action*/, int /*value*/) { return {}; }
};

// The voice a solo left alone, and the mutes it gives back.
struct SoloState {
    int voice = -1;
    std::vector<bool> mutedBefore;
};

// A unit with sixteen pads, buttons and encoders: what its layout's gestures do.
// A unit's class reads its messages and draws its lights and screen.
class PadController : public Panel {
public:
    // Seconds, for the confirmations; a test replaces it.
    void setClock(std::function<double()> now) { m_now = std::move(now); }
    // Takes a layout's gestures in place of the ones it has. false, and why,
    // leaves those as they are.
    bool setLayout(const std::string& json, std::string* error = nullptr);
    // Two units of one host share this, so that either can end a solo.
    void shareSolo(SoloState* s) { m_solo = s; }
    std::vector<Report> poll() override;
    void attached() override;

protected:
    static constexpr int kGridPads = 16;
    enum PadLook : uint8_t { kOff, kVoice, kSelected, kMuted, kStepOff, kStepOn, kHead };

    // What a unit is to show.
    struct View {
        PadLook pads[kGridPads] = {};  // pad 0 bottom left
        std::vector<uint8_t> buttons;  // 0 unlit, 1 does something, 2 on or held
        bool steps = false, rec = false;
        int voices = 0, selected = 0, page = 0, length = 0, param = 0;
        std::string hint, hintValue;  // what the held button will do
        std::string prompt;           // a press to be made again
        std::string turned, turnedValue;  // what an encoder just changed
    };

    PadController(DrumHost& host, ControlNames names, const char* layout, int paramsShown);

    // For feed(), with the mutex held. Voices to trigger are added to `hits`.
    void strike(int pad, std::vector<int>& hits);
    void key(int voice, std::vector<int>& hits);  // plays and selects
    void press(int button, bool down);
    void turn(int encoder, int delta);
    void consume();  // what is held was used: letting go is not a press
    bool woken();    // whether the app should be woken

    // The pad counted from the top left, 0-15.
    virtual int number(int pad) const = 0;
    // App thread.
    virtual std::vector<Report> draw(const View& view) = 0;
    // With the mutex held: forget what was held and what was sent.
    virtual void reset() = 0;

    DrumHost& m_host;
    std::mutex m_mutex;  // everything below, and a unit's input state

private:
    struct Action {
        std::string name;
        int voice = 0, value = 0;
        bool confirm = false;
        std::string label = {};
        int encoder = -1;
    };
    void emit(const Gesture& g, int voice, int value, int encoder = -1);
    void timers();  // long and double presses
    bool supported(const std::string& action) const;
    bool usable(int button) const;
    // The last pressed of the held buttons that take the pads or an encoder, or -1.
    int modifier() const;
    bool can(unsigned f) const { return (m_features & f) != 0; }
    void apply(const Action& a);
    bool confirmed(const Action& a, const std::string& what);
    void unsolo();

    const ControlNames m_names;
    const int m_stride;  // parameters shown at once
    std::vector<Action> m_actions;
    Layout m_layout;
    std::set<std::string> m_custom;  // the app's own actions that it handles
    std::vector<int> m_order;        // held buttons, the first pressed first
    std::vector<uint8_t> m_used;     // something else happened while held
    std::vector<uint8_t> m_down;
    std::vector<double> m_downAt, m_doubleUntil;
    bool m_steps = false, m_rec = false;
    bool m_changed = false;  // a pad or button since the last wake
    int m_selected = 0, m_page = 0, m_param = 0, m_voices = 0;
    int m_copyFrom = -1;
    unsigned m_features = 0;
    // the app thread's alone
    std::function<double()> m_now;
    std::string m_readout, m_prompt, m_turned, m_turnedValue;
    Action m_pending;
    double m_deadline = 0;
    SoloState m_ownSolo;
    SoloState* m_solo = &m_ownSolo;
};

// The Maschine Mikro MK2.
class Controller : public PadController {
public:
    explicit Controller(DrumHost& host);
    int vendorId() const override { return mikro::kVendorId; }
    int productId() const override { return mikro::kProductId; }
    const char* name() const override { return "Maschine Mikro MK2"; }
    void feed(const uint8_t* data, size_t size) override;
    std::vector<Report> dark() const override;

private:
    int number(int pad) const override { return (3 - pad / 4) * 4 + pad % 4; }
    std::vector<Report> draw(const View& view) override;
    void reset() override;

    bool m_padDown[mikro::kPads] = {};
    int m_encoder = -1;
    // the app thread's alone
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

class LaunchkeyController;  // launchkey.h
class MidiUnit;             // midi.h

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
    LaunchkeyController& launchkey() { return *m_launchkey; }

private:
    struct Impl;
    std::mutex m_triggers;
    SoloState m_solo;
    Controller m_controller;
    DeckController m_deck;
    std::unique_ptr<LaunchkeyController> m_launchkey;
    std::unique_ptr<Impl> m_impl, m_deckImpl;
    std::unique_ptr<MidiUnit> m_midi;
};

}  // namespace opsl::drumpad
