// Reads the "gestures" of an OPSL layout document, with no JSON library.
// SPDX-License-Identifier: Unlicense
#include "layout.h"

#include <cctype>
#include <cstdlib>
#include <vector>

namespace opsl::drumpad {

namespace {

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double number = 0;
    std::string text;
    std::vector<std::pair<std::string, Value>> members;  // an array's have no key
    const Value* get(const char* key) const {
        for (const auto& m : members)
            if (m.first == key) return &m.second;
        return nullptr;
    }
};

struct Reader {
    const char* at;
    bool ok = true;
    void space() {
        while (std::isspace(static_cast<unsigned char>(*at))) ++at;
    }
    bool eat(char c) {
        space();
        if (*at != c) return false;
        ++at;
        return true;
    }
    std::string string() {
        std::string out;
        if (!eat('"')) {
            ok = false;
            return out;
        }
        while (*at && *at != '"') {
            char c = *at++;
            if (c == '\\' && *at) {
                c = *at++;
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                else if (c == 'u') {  // the unit's screen is ASCII
                    for (int i = 0; i < 4 && *at; ++i) ++at;
                    c = '?';
                }
            }
            out += c;
        }
        if (*at != '"') ok = false;
        else ++at;
        return out;
    }
    Value value(int depth) {
        Value v;
        space();
        if (depth > 16) {
            ok = false;
        } else if (*at == '{' || *at == '[') {
            const bool object = *at++ == '{';
            const char close = object ? '}' : ']';
            v.type = object ? Value::Object : Value::Array;
            if (eat(close)) return v;
            do {
                std::string key;
                if (object) {
                    key = string();
                    if (!eat(':')) ok = false;
                }
                if (!ok) return v;
                v.members.emplace_back(std::move(key), value(depth + 1));
            } while (ok && eat(','));
            if (!eat(close)) ok = false;
        } else if (*at == '"') {
            v.type = Value::String;
            v.text = string();
        } else if (std::string(at, 0, 4) == "true" || std::string(at).rfind("null", 0) == 0) {
            v.type = *at == 't' ? Value::Bool : Value::Null;
            v.number = *at == 't';
            at += 4;
        } else if (std::string(at).rfind("false", 0) == 0) {
            v.type = Value::Bool;
            at += 5;
        } else {
            char* end = nullptr;
            v.type = Value::Number;
            v.number = std::strtod(at, &end);
            if (end == at) ok = false;
            at = end;
        }
        return v;
    }
};

int indexOf(const std::vector<std::string>& names, const std::string& name) {
    for (size_t i = 0; i < names.size(); ++i)
        if (names[i] == name) return int(i);
    return -1;
}

bool gesture(const Value& v, Gesture& out) {
    const Value* action = v.get("action");
    if (!action || action->type != Value::String || action->text.empty()) return false;
    out.action = action->text;
    if (const Value* n = v.get("value")) out.value = int(n->number);
    if (const Value* c = v.get("confirm")) out.confirm = c->number != 0;
    if (const Value* l = v.get("label")) out.label = l->text;
    return true;
}

}  // namespace

bool Layout::parse(const std::string& json, const ControlNames& names, Layout& out, std::string& error) {
    Reader reader{json.c_str()};
    const Value doc = reader.value(0);
    reader.space();
    if (!reader.ok || *reader.at) {
        error = "not JSON";
        return false;
    }
    const Value* gestures = doc.get("gestures");
    if (!gestures || gestures->type != Value::Object) {
        error = "no gestures";
        return false;
    }
    Layout layout;
    layout.buttons.resize(names.buttons.size());
    layout.turns.resize(names.encoders.size());
    for (const auto& [control, kinds] : gestures->members) {
        const int e = indexOf(names.encoders, control);
        const int b = indexOf(names.buttons, control);
        if (e < 0 && b < 0) {
            error = "no control " + control;
            return false;
        }
        for (const auto& [kind, v] : kinds.members) {
            bool good = false;
            if (e >= 0) {
                good = kind == "turn" && gesture(v, layout.turns[size_t(e)]);
            } else if (kind == "hold_press") {
                good = true;
                for (const auto& [other, then] : v.members) {
                    const int o = indexOf(names.buttons, other);
                    good = good && o >= 0 && gesture(then, layout.buttons[size_t(b)].holdPress[o]);
                }
            } else {
                ControlMap& c = layout.buttons[size_t(b)];
                Gesture* g = kind == "press"          ? &c.press
                             : kind == "double_press" ? &c.doublePress
                             : kind == "long_press"   ? &c.longPress
                             : kind == "hold_pad"     ? &c.holdPad
                             : kind == "hold_turn"    ? &c.holdTurn
                                                      : nullptr;
                good = g && gesture(v, *g);
            }
            if (!good) {
                error = control + ": bad " + kind;
                return false;
            }
        }
    }
    out = std::move(layout);
    return true;
}

}  // namespace opsl::drumpad
