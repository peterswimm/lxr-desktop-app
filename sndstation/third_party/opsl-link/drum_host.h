// What a drum machine implements to have a panel: the interface alone, with no
// device in it. drumpad.h puts units behind it here; ../link/opsl_link.h puts
// the control-surface service behind it.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <string>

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

}  // namespace opsl::drumpad
