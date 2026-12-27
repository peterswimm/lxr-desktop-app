// A layout's "gestures": what each labelled control of the Mikro does.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <map>
#include <string>

#include "mikro_surface.h"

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

struct Layout {
    ControlMap buttons[mikro::kButtons];
    Gesture turn;  // the encoder, nothing held
    // false, and why in `error`, for text that is not a layout with gestures.
    static bool parse(const std::string& json, Layout& out, std::string& error);
};

}  // namespace opsl::drumpad
