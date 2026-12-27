// A small JSON reader and string writer, with no library: a layout's gestures
// (layout.cpp) and the app protocol's messages (../opsld).
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace opsl::json {

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double number = 0;  // a Bool's too: 0 or 1
    std::string text;
    std::vector<std::pair<std::string, Value>> members;  // an array's have no key

    const Value* get(const char* key) const {
        for (const auto& m : members)
            if (m.first == key) return &m.second;
        return nullptr;
    }
};

namespace detail {

constexpr int kDepth = 32;
constexpr int kValues = 500000;  // bounds what one message can make us allocate

struct Reader {
    const char* at;
    bool ok = true;
    int left = kValues;

    void space() {
        while (std::isspace(static_cast<unsigned char>(*at))) ++at;
    }
    bool eat(char c) {
        space();
        if (*at != c) return false;
        ++at;
        return true;
    }
    int hex4() {
        int v = 0;
        for (int i = 0; i < 4; ++i) {
            const int c = std::tolower(static_cast<unsigned char>(*at));
            if (!std::isxdigit(c)) {
                ok = false;
                return 0;
            }
            v = v * 16 + (c <= '9' ? c - '0' : c - 'a' + 10);
            ++at;
        }
        return v;
    }
    std::string string() {
        std::string out;
        if (!eat('"')) {
            ok = false;
            return out;
        }
        while (ok && *at && *at != '"') {
            char c = *at++;
            if (c == '\\' && *at) {
                c = *at++;
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                else if (c == 'r') c = '\r';
                else if (c == 'b') c = '\b';
                else if (c == 'f') c = '\f';
                else if (c == 'u') {  // the units' screens are ASCII
                    const int code = hex4();
                    c = code > 0 && code < 128 ? static_cast<char>(code) : '?';
                }
            }
            out += c;
        }
        if (*at != '"') ok = false;
        else ++at;
        return out;
    }
    bool word(const char* w) {
        const size_t n = std::strlen(w);
        if (std::strncmp(at, w, n) != 0) return false;
        at += n;
        return true;
    }
    Value value(int depth) {
        Value v;
        space();
        if (depth > kDepth || --left < 0) {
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
        } else if (word("true")) {
            v.type = Value::Bool;
            v.number = 1;
        } else if (word("false")) {
            v.type = Value::Bool;
        } else if (!word("null")) {
            char* end = nullptr;
            v.type = Value::Number;
            v.number = std::strtod(at, &end);
            if (end == at || !std::isfinite(v.number)) ok = false;
            else at = end;
        }
        return v;
    }
};

}  // namespace detail

// false for text that is not one JSON value, or is deeper or larger than a
// message has reason to be.
inline bool parse(const std::string& text, Value& out) {
    if (text.find('\0') != std::string::npos) return false;
    detail::Reader reader{text.c_str()};
    Value v = reader.value(0);
    reader.space();
    if (!reader.ok || *reader.at) return false;
    out = std::move(v);
    return true;
}

// A string as JSON writes it, quotes included.
inline std::string quote(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') out += '\\', out += c;
        else if (u < 32) {
            char escaped[8];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", unsigned(u));
            out += escaped;
        } else {
            out += c;
        }
    }
    return out + '"';
}

}  // namespace opsl::json
