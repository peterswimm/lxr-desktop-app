// A layout's "gestures": what each labelled control of a unit does.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <map>
#include <string>
#include <vector>

namespace opsl::drumpad {

struct Gesture {
    std::string action;  // empty: nothing mapped
    int value = 1;
    bool confirm = false;
    std::string label;
    explicit operator bool() const { return !action.empty(); }
};

struct ControlMap {
    Gesture press, doublePress, longPress, holdPad, holdTurn;
    std::map<int, Gesture> holdPress;  // by the other button
};

// A unit's controls, as its surface file's layouts name them.
struct ControlNames {
    std::vector<std::string> buttons, encoders;
};

struct Layout {
    std::vector<ControlMap> buttons;  // as ControlNames::buttons
    std::vector<Gesture> turns;       // an encoder turned, nothing held
    // false, and why in `error`, for text that is not a layout with gestures
    // for these controls.
    static bool parse(const std::string& json, const ControlNames& names, Layout& out, std::string& error);
};

}  // namespace opsl::drumpad
