// The behaviour described in drumpad.h, and the Mikro's reports in and out.
// SPDX-License-Identifier: Unlicense
#include "drumpad.h"

#include <algorithm>
#include <chrono>

#include "font.h"
#include "mikro_layout.h"

namespace opsl::drumpad {

using namespace mikro;

namespace {

// Pads count from the bottom left; steps read from the top left. The same
// formula goes both ways.
int padToStep(int pad) { return (3 - pad / 4) * 4 + pad % 4; }

struct Color {
    int r, g, b;
};
constexpr Color kOff{0, 0, 0}, kVoice{0, 20, 40}, kSelected{0, 90, kLightMax}, kMuted{40, 0, 0},
    kStepOff{6, 6, 6}, kStepOn{kLightMax, 60, 0}, kHead{kLightMax, kLightMax, kLightMax};
constexpr int kDim = 14;           // a button that does something
constexpr double kConfirm = 2.0;   // seconds to press again
constexpr double kLong = 0.5;      // seconds held for a long press
constexpr double kDouble = 0.3;    // seconds for the second press of a double

void setPad(Report& lights, int pad, Color c) {
    const int at = kPadLights[pad];
    lights[at] = uint8_t(c.r);
    lights[at + 1] = uint8_t(c.g);
    lights[at + 2] = uint8_t(c.b);
}

// Four lines of sixteen characters.
std::vector<Report> screen(const std::string (&lines)[4]) {
    bool lit[kScreenHeight][kScreenWidth] = {};
    for (int row = 0; row < 4; ++row)
        for (size_t col = 0; col < lines[row].size() && col < kScreenWidth / 8; ++col) {
            unsigned char ch = static_cast<unsigned char>(lines[row][col]);
            if (ch < 32 || ch > 126) ch = '?';
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 8; ++x)
                    if (kFont[ch - 32][y] & (0x80 >> x)) lit[row * 16 + y][col * 8 + x] = true;
        }
    std::vector<Report> reports;
    for (int c = 0; c < kChunks; ++c) {
        Report r{uint8_t(kScreenReport)};
        for (int h = 0; h < kChunkHeader; ++h) r.push_back(uint8_t(kChunkHeaders[c][h]));
        for (int page = 0; page < kScreenHeight / 8; ++page)
            for (int x = c * kChunkWidth; x < (c + 1) * kChunkWidth; ++x) {
                uint8_t byte = 0;
                for (int bit = 0; bit < 8; ++bit)
                    if (lit[page * 8 + bit][x]) byte |= uint8_t(1 << bit);
                r.push_back(byte);
            }
        reports.push_back(std::move(r));
    }
    return reports;
}

Report blankLights() {
    Report r(kLightSize, 0);
    r[0] = uint8_t(kLightReport);
    return r;
}

}  // namespace

Controller::Controller(DrumHost& host) : m_host(host) {
    m_now = [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    std::string error;
    Layout::parse(mikro::kDefaultLayout, m_layout, error);
}

bool Controller::setLayout(const std::string& json, std::string* error) {
    Layout layout;
    std::string why;
    if (!Layout::parse(json, layout, why)) {
        if (error) *error = why;
        return false;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_layout = std::move(layout);
    return true;
}

bool Controller::supported(const std::string& a) const {
    static const std::pair<const char*, unsigned> needs[] = {
        {"erase_voice", kCanErase}, {"clear_pattern", kCanClearAll}, {"copy_voice", kCanCopy},
        {"pattern", kCanPatterns},  {"length", kCanLength},          {"swing", kCanSwing},
        {"tempo", kCanTempo},       {"level", kCanLevel},            {"favourite", kCanFavourites},
        {"view_next", kCanViews},   {"kit", kCanKits}};
    for (const auto& [name, feature] : needs)
        if (a == name) return can(feature);
    for (const char* name : {"select", "mute", "solo", "steps_mode", "record", "play", "restart", "step",
                             "param_step", "bank_next", "param", "voice", "coarse"})
        if (a == name) return true;
    return m_custom.count(a) != 0;
}

bool Controller::usable(int b) const {
    const ControlMap& c = m_layout.buttons[b];
    for (const Gesture* g : {&c.press, &c.doublePress, &c.longPress, &c.holdPad, &c.holdTurn})
        if (*g && supported(g->action)) return true;
    for (const auto& [other, g] : c.holdPress)
        if (supported(g.action)) return true;
    return false;
}

int Controller::modifier() const {
    for (auto it = m_order.rbegin(); it != m_order.rend(); ++it) {
        const ControlMap& c = m_layout.buttons[*it];
        const bool takes = c.holdPad || (c.holdTurn && c.holdTurn.action != "coarse");
        if (takes && usable(*it)) return *it;
    }
    return -1;
}

// With the mutex held. Modes change at once; the rest waits for the app thread.
void Controller::emit(const Gesture& g, int voice, int value) {
    if (!g || !supported(g.action)) return;
    m_changed = true;
    if (g.action == "steps_mode") {
        m_steps = !m_steps;
        m_page = 0;
    } else if (g.action == "record") {
        m_rec = !m_rec;
    } else {
        m_actions.push_back({g.action, voice, value, g.confirm, g.label});
    }
}

void Controller::feed(const uint8_t* data, size_t size) {
    if (size == 0) return;
    std::vector<int> hits;
    bool used = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const int id = data[0];
        if (id == kButtonReport) {
            for (int b = 0; b < kButtons; ++b) {
                const size_t byte = size_t(kButtonBits[b] / 8);
                if (byte >= size) continue;
                const bool down = data[byte] & (1 << (kButtonBits[b] % 8));
                if (down != m_buttonDown[b]) {
                    m_buttonDown[b] = down;
                    button(b, down);
                    m_changed = true;
                }
            }
        }
        if (id == kEncoderReport && size_t(kEncoderOffset) < size) {
            const int range = 1 << kEncoderBits;
            const int now = data[kEncoderOffset] & (range - 1);
            // The first report only says where the counter stands.
            if (m_encoder >= 0 && now != m_encoder) {
                int delta = (now - m_encoder + range) % range;
                if (delta > range / 2) delta -= range;
                turn(delta);
            }
            m_encoder = now;
        }
        if (id == kPadReport) {
            const int valueBits = 16 - kPadKeyBits;
            for (size_t at = kPadOffset; at + 1 < size; at += 2) {
                const int word = data[at] | data[at + 1] << 8;
                const int key = word >> valueBits, raw = word & ((1 << valueBits) - 1);
                const int* found = std::find(kPadKeys, kPadKeys + kPads, key);
                if (found == kPadKeys + kPads) continue;
                const int i = int(found - kPadKeys);
                if (!m_padDown[i] && raw > kPadPress) {
                    m_padDown[i] = true;
                    m_changed = true;
                    const int before = m_selected;
                    const bool plays = !m_steps && modifier() < 0 && i < m_voices;
                    pad(i);
                    if (plays) {
                        hits.push_back(i);
                        if (m_rec) m_actions.push_back({"_record", i});
                    }
                    if (m_selected != before) m_param = 0;
                } else if (m_padDown[i] && raw < kPadRelease) {
                    m_padDown[i] = false;
                }
            }
        }
        used = !m_actions.empty() || m_changed;
        m_changed = false;
    }
    for (int voice : hits) hit(m_host, voice);
    if (used) m_host.wake();
}

void Controller::pad(int i) {
    for (int b : m_order) m_used[b] = true;
    const int number = padToStep(i);  // 0-15, from the top left
    const int mod = modifier();
    if (mod < 0) {
        if (m_steps) m_actions.push_back({"_toggle", m_selected, m_page * kPads + number});
        else if (i < m_voices) m_selected = i;
        return;
    }
    const Gesture g = m_layout.buttons[mod].holdPad;
    if (!g || !supported(g.action)) return;
    if (g.action == "pattern" || g.action == "kit") emit(g, 0, number);
    else if (g.action == "length") emit(g, m_selected, number + 1);
    else if (g.action == "select" || g.action == "mute" || g.action == "solo" || g.action == "erase_voice" ||
             g.action == "copy_voice") {
        if (i >= m_voices) return;
        if (g.action == "select") {
            m_selected = i;
        } else if (g.action != "copy_voice") {
            emit(g, i, 0);
        } else if (m_copyFrom < 0) {
            m_copyFrom = i;
        } else {
            if (i != m_copyFrom) emit(g, m_copyFrom, i);
            m_copyFrom = -1;
        }
    } else {
        emit(g, m_selected, i);  // the app's own
    }
}

void Controller::turn(int delta) {
    for (int b : m_order) {
        m_used[b] = true;
        const Gesture& g = m_layout.buttons[b].holdTurn;
        if (g.action == "coarse") delta *= g.value;
    }
    const int mod = modifier();
    Gesture g = m_layout.turn;
    if (mod >= 0 && m_layout.buttons[mod].holdTurn) g = m_layout.buttons[mod].holdTurn;
    if (!g || !supported(g.action)) return;
    if (g.action == "voice") {
        const int to = std::clamp(m_selected + (delta > 0 ? 1 : -1), 0, std::max(0, m_voices - 1));
        if (to != m_selected) m_selected = to, m_param = 0;
        m_changed = true;
    } else if (g.action == "param") {
        emit(g, m_selected, delta * g.value);
    } else {
        emit(g, m_selected, delta);
    }
}

void Controller::button(int b, bool down) {
    const ControlMap& c = m_layout.buttons[b];
    if (c.holdPad.action == "copy_voice") m_copyFrom = -1;
    const bool waits = c.holdPad || c.holdTurn || !c.holdPress.empty() || c.longPress || c.doublePress;
    if (down) {
        // another held button may make something else of this one
        for (int held : m_order) {
            const auto found = m_layout.buttons[held].holdPress.find(b);
            m_used[held] = true;
            if (found == m_layout.buttons[held].holdPress.end()) continue;
            emit(found->second, m_selected, found->second.value);
            m_used[b] = true;
            m_order.push_back(b);
            return;
        }
        m_order.push_back(b);
        m_used[b] = false;
        m_downAt[b] = m_now();
        if (!waits) emit(c.press, m_selected, c.press.value);
        return;
    }
    m_order.erase(std::remove(m_order.begin(), m_order.end(), b), m_order.end());
    if (!waits || m_used[b]) return;
    if (!c.doublePress) {
        emit(c.press, m_selected, c.press.value);
    } else if (m_now() < m_doubleUntil[b]) {
        m_doubleUntil[b] = 0;
        emit(c.doublePress, m_selected, c.doublePress.value);
    } else {
        m_doubleUntil[b] = m_now() + kDouble;
    }
}

void Controller::timers() {
    const double now = m_now();
    for (int b : m_order) {
        const Gesture& g = m_layout.buttons[b].longPress;
        if (g && !m_used[b] && now - m_downAt[b] >= kLong) {
            m_used[b] = true;  // the release is not a press
            emit(g, m_selected, g.value);
        }
    }
    for (int b = 0; b < kButtons; ++b)
        if (m_doubleUntil[b] > 0 && now >= m_doubleUntil[b]) {
            m_doubleUntil[b] = 0;
            emit(m_layout.buttons[b].press, m_selected, m_layout.buttons[b].press.value);
        }
}

// The first press only asks; the same one again in time goes ahead.
bool Controller::confirmed(const Action& a, const std::string& what) {
    if (!a.confirm) return true;
    const bool again = !m_prompt.empty() && m_pending.name == a.name && m_pending.voice == a.voice &&
                       m_pending.value == a.value && m_now() < m_deadline;
    if (again) {
        m_prompt.clear();
        return true;
    }
    m_pending = a;
    m_prompt = what;
    m_deadline = m_now() + kConfirm;
    return false;
}

void Controller::unsolo() {
    if (m_solo < 0) return;
    for (size_t v = 0; v < m_mutedBefore.size(); ++v) m_host.setMuted(int(v), m_mutedBefore[v]);
    m_solo = -1;
}

// The host is called with the lock free: feed() must never wait on the app.
void Controller::apply(const Action& a) {
    int selected, page, param;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        selected = m_selected;
        page = m_page;
        param = m_param;
    }
    const std::string& is = a.name;
    if (is == "mute") {
        m_host.setMuted(a.voice, !m_host.muted(a.voice));
    } else if (is == "solo") {
        if (m_features & kOwnSolo) {
            m_host.toggleSolo(a.voice);
            return;
        }
        const bool off = m_solo == a.voice;
        unsolo();
        if (off) return;
        const int n = m_host.voices();
        m_mutedBefore.assign(size_t(n), false);
        for (int v = 0; v < n; ++v) m_mutedBefore[size_t(v)] = m_host.muted(v);
        for (int v = 0; v < n; ++v) m_host.setMuted(v, v != a.voice);
        m_solo = a.voice;
    } else if (is == "_toggle") {
        if (a.value < m_host.steps(a.voice)) m_host.setStep(a.voice, a.value, !m_host.step(a.voice, a.value));
    } else if (is == "_record") {
        const int at = m_host.playing() ? m_host.playhead(a.voice) : -1;
        if (at >= 0 && !m_host.step(a.voice, at)) m_host.setStep(a.voice, at, true);
    } else if (is == "step") {
        // the next 16 steps in steps mode, else the next pattern
        bool steps;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            steps = m_steps;
        }
        if (steps) {
            const int last = std::max(0, (m_host.steps(selected) - 1) / kPads);
            std::lock_guard<std::mutex> lock(m_mutex);
            m_page = std::clamp(page + a.value, 0, last);
        } else if (can(kCanPatterns)) {
            const int n = m_host.patterns();
            if (n > 1) m_host.setPattern(((m_host.pattern() + a.value) % n + n) % n);
        }
    } else if (is == "play") {
        if (confirmed(a, "PLAY / STOP?")) m_host.setPlaying(!m_host.playing());
    } else if (is == "restart") {
        if (confirmed(a, "RESTART?")) m_host.restart();
    } else if (is == "param") {
        if (param < m_host.params(a.voice)) m_host.nudge(a.voice, param, a.value);
    } else if (is == "param_step") {
        const int n = m_host.params(selected);
        std::lock_guard<std::mutex> lock(m_mutex);
        if (n > 0) m_param = ((param + a.value) % n + n) % n;
    } else if (is == "favourite") {
        const int to = m_host.favourite(a.voice, a.value);
        std::lock_guard<std::mutex> lock(m_mutex);
        if (to >= 0) m_param = to;
    } else if (is == "bank_next") {
        if (m_host.banks() > 1) {
            unsolo();
            m_host.setBank((m_host.bank() + 1) % m_host.banks());
        }
    } else if (is == "pattern") {
        if (a.value < m_host.patterns() && confirmed(a, "PATTERN " + std::to_string(a.value + 1) + "?"))
            m_host.setPattern(a.value);
    } else if (is == "length") {
        m_host.setLength(a.voice, a.value);
    } else if (is == "swing") {
        m_readout = m_host.nudgeSwing(a.value);
    } else if (is == "tempo") {
        m_readout = m_host.nudgeTempo(a.value);
    } else if (is == "level") {
        m_readout = m_host.nudgeLevel(a.voice, a.value);
    } else if (is == "view_next") {
        m_host.nextView();
    } else if (is == "kit") {
        if (a.value < m_host.kits() && confirmed(a, "LOAD KIT " + std::to_string(a.value + 1) + "?"))
            m_host.loadKit(a.value);
    } else if (is == "erase_voice") {
        if (confirmed(a, "ERASE " + m_host.voiceName(a.voice) + "?")) m_host.clearVoice(a.voice);
    } else if (is == "clear_pattern") {
        if (confirmed(a, "ERASE PATTERN?")) m_host.clearPattern();
    } else if (is == "copy_voice") {
        m_host.copyVoice(a.voice, a.value);
    } else if (confirmed(a, (a.label.empty() ? a.name : a.label) + "?")) {
        m_readout = m_host.act(a.name, a.value);
    }
}

std::vector<Report> Controller::poll() {
    const unsigned features = m_host.features();
    std::set<std::string> names, custom;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto name = [&](const Gesture& g) {
            if (g) names.insert(g.action);
        };
        name(m_layout.turn);
        for (const ControlMap& c : m_layout.buttons) {
            for (const Gesture* g : {&c.press, &c.doublePress, &c.longPress, &c.holdPad, &c.holdTurn}) name(*g);
            for (const auto& [other, g] : c.holdPress) name(g);
        }
    }
    for (const std::string& n : names)
        if (m_host.handles(n)) custom.insert(n);
    std::vector<Action> actions;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_features = features;
        m_custom = std::move(custom);
        timers();
        actions.swap(m_actions);
    }
    for (const Action& a : actions) apply(a);
    if (!m_prompt.empty() && m_now() >= m_deadline) m_prompt.clear();

    const int voices = std::min(m_host.voices(), kPads);
    int selected;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_voices = voices;
        m_selected = std::clamp(m_selected, 0, std::max(0, voices - 1));
        selected = m_selected;
    }
    const int length = voices ? m_host.steps(selected) : 0;
    int page, param, copyFrom;
    bool steps, rec, turning = false;
    Gesture pads, knob;  // what the held button makes of them
    bool down[kButtons], glows[kButtons];
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_page = std::min(m_page, std::max(0, (length - 1) / kPads));
        page = m_page;
        param = m_param;
        steps = m_steps;
        rec = m_rec;
        copyFrom = m_copyFrom;
        const int mod = modifier();
        if (mod >= 0) pads = m_layout.buttons[mod].holdPad, knob = m_layout.buttons[mod].holdTurn;
        for (int b : m_order) turning = turning || m_layout.buttons[b].holdTurn;
        for (int b = 0; b < kButtons; ++b) down[b] = m_buttonDown[b], glows[b] = usable(b);
    }
    if (!turning) m_readout.clear();

    Report lights = blankLights();
    const bool playing = m_host.playing();
    const int head = voices && playing ? m_host.playhead(selected) : -1;
    const std::string& is = pads.action;
    const bool byVoice = pads && is != "pattern" && is != "length" && is != "kit";
    const int patterns = can(kCanPatterns) ? std::min(m_host.patterns(), kPads) : 0;
    const int kits = can(kCanKits) ? std::min(m_host.kits(), kPads) : 0;
    for (int i = 0; i < kPads; ++i) {
        const int number = padToStep(i);
        Color c = kOff;
        if (is == "pattern") {
            if (number < patterns) c = number == m_host.pattern() ? kHead : kVoice;
        } else if (is == "length") {
            if (can(kCanLength)) c = number < length ? kStepOn : kStepOff;
        } else if (is == "kit") {
            if (number < kits) c = kVoice;
        } else if (steps && !byVoice) {
            const int s = page * kPads + number;
            if (s < length) c = s == head ? kHead : m_host.step(selected, s) ? kStepOn : kStepOff;
        } else if (i < voices) {
            const bool solo = (m_features & kOwnSolo) ? m_host.soloed(i) : i == m_solo;
            c = i == copyFrom  ? kHead
                : m_host.muted(i) ? kMuted
                : is == "solo" && solo ? kStepOn
                : i == selected ? kSelected
                                : kVoice;
        }
        setPad(lights, i, c);
    }
    // A button that does something glows; bright while it is on or held.
    for (int b = 0; b < kButtons; ++b) {
        if (b == kEncoderPush) continue;
        const Gesture& press = m_layout.buttons[b].press;
        bool lit = glows[b];
        bool on = down[b];
        if (press.action == "play") on = playing;
        else if (press.action == "record") on = rec;
        else if (press.action == "steps_mode") on = steps;
        else if (press.action == "bank_next") lit = m_host.banks() > 1;
        else if (press.action == "step")
            lit = !steps ? can(kCanPatterns)
                         : press.value < 0 ? page > 0 : (page + 1) * kPads < length;
        if (b == kGroup) {
            lights[kGroupLight] = 0;
            lights[kGroupLight + 1] = lights[kGroupLight + 2] = uint8_t(!lit ? 0 : on ? kLightMax : kDim);
        } else {
            lights[kButtonLights[b]] = !lit ? 0 : on ? kLightMax : kDim;
        }
    }

    std::string lines[4];
    lines[0] = m_host.title() + (rec ? " REC" : "");
    if (voices) {
        lines[1] = m_host.voiceName(selected) + (m_host.muted(selected) ? " MUTE" : "");
        const int n = m_host.params(selected);
        if (param < n) {
            const Param p = m_host.param(selected, param);
            lines[2] = p.name;
            lines[3] = p.value;
        }
        if (steps) {
            // Steps mode gives the top line to the page.
            lines[0] = "STEPS " + std::to_string(page * kPads + 1) + "-" +
                       std::to_string(std::min(length, (page + 1) * kPads)) + (rec ? " REC" : "");
        }
    }
    // A held button says what it will do.
    auto hint = [&](const std::string& what, const std::string& value = {}) {
        lines[0] = what;
        lines[2] = value;
        lines[3].clear();
    };
    const std::string& label = pads ? pads.label : knob.label;
    if (!label.empty()) hint(label, m_readout);
    else if (is == "mute") hint("MUTE: HIT A PAD");
    else if (is == "solo") hint("SOLO: HIT A PAD");
    else if (is == "erase_voice") hint("ERASE: HIT A PAD");
    else if (is == "copy_voice") hint(copyFrom < 0 ? "COPY FROM?" : "COPY TO?");
    else if (is == "pattern") hint("PATTERN " + std::to_string(m_host.pattern() + 1));
    else if (is == "length")
        hint(can(kCanLength) ? "LENGTH " + std::to_string(length) : "SWING",
             m_readout.empty() ? "" : "SWING " + m_readout);
    else if (is == "kit") hint("KIT: HIT A PAD");
    else if (knob.action == "tempo" && can(kCanTempo)) hint("TEMPO", m_readout);
    else if (knob.action == "level" && can(kCanLevel)) hint("LEVEL", m_readout);
    if (!m_prompt.empty()) {
        lines[2] = m_prompt;
        lines[3] = "PRESS AGAIN";
    }

    std::vector<Report> out;
    if (lights != m_lights) out.push_back(m_lights = std::move(lights));
    std::vector<Report> drawn = screen(lines);
    if (drawn != m_screen) {
        m_screen = drawn;
        out.insert(out.end(), drawn.begin(), drawn.end());
    }
    return out;
}

void Controller::attached() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_actions.clear();
    m_copyFrom = -1;
    m_order.clear();
    std::fill(std::begin(m_doubleUntil), std::end(m_doubleUntil), 0.0);
    std::fill(std::begin(m_padDown), std::end(m_padDown), false);
    std::fill(std::begin(m_buttonDown), std::end(m_buttonDown), false);
    m_encoder = -1;
    m_lights.clear();
    m_screen.clear();
    m_host.wake();
}

std::vector<Report> Controller::dark() const {
    const std::string lines[4];
    std::vector<Report> out = screen(lines);
    out.push_back(blankLights());
    return out;
}

}  // namespace opsl::drumpad
