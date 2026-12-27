// The behaviour described in drumpad.h, and the Mikro's reports in and out.
// SPDX-License-Identifier: Unlicense
#include "drumpad.h"

#include <algorithm>
#include <chrono>

#include "font.h"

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
constexpr int kCoarse = 8;         // an encoder pushed in
constexpr double kConfirm = 2.0;   // seconds to press again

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
}

Controller::Held Controller::held() const {
    auto down = [this](int b) { return m_buttonDown[b]; };
    if (down(kMute)) return Held::Mute;
    if (down(kSolo)) return Held::Solo;
    if (down(kErase) && (can(kCanErase) || can(kCanClearAll))) return Held::Erase;
    if (down(kDuplicate) && can(kCanCopy)) return Held::Duplicate;
    if (down(kPattern) && can(kCanPatterns)) return Held::Pattern;
    if (down(kGrid) && (can(kCanLength) || can(kCanSwing))) return Held::Grid;
    if (down(kScene) && can(kCanKits)) return Held::Scene;
    if (down(kShift) || down(kSelect)) return Held::Select;
    return Held::None;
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
                    pad(i);
                    if (!m_steps && held() == Held::None && i < m_voices) {
                        hits.push_back(i);
                        if (m_rec) m_actions.push_back({Action::Record, i, 0});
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
    const Held mod = held();
    const int number = padToStep(i);  // 0-15, from the top left
    switch (mod) {
        case Held::Pattern: m_actions.push_back({Action::Pattern, 0, number}); return;
        case Held::Grid:
            if (can(kCanLength)) m_actions.push_back({Action::Length, m_selected, number + 1});
            return;
        case Held::Scene: m_actions.push_back({Action::Kit, 0, number}); return;
        default: break;
    }
    if (mod == Held::None && m_steps) {
        m_actions.push_back({Action::Toggle, m_selected, m_page * kPads + number});
        return;
    }
    if (i >= m_voices) return;
    switch (mod) {
        case Held::Mute: m_actions.push_back({Action::Mute, i, 0}); break;
        case Held::Solo: m_actions.push_back({Action::Solo, i, 0}); break;
        case Held::Erase:
            if (can(kCanErase)) m_actions.push_back({Action::Erase, i, 0});
            break;
        case Held::Duplicate:
            if (m_copyFrom < 0) {
                m_copyFrom = i;
            } else {
                if (i != m_copyFrom) m_actions.push_back({Action::Copy, m_copyFrom, i});
                m_copyFrom = -1;
            }
            break;
        default: m_selected = i;
    }
}

void Controller::turn(int delta) {
    if (m_buttonDown[kEncoderPush]) delta *= kCoarse;
    if (m_buttonDown[kNav]) {
        const int to = std::clamp(m_selected + (delta > 0 ? 1 : -1), 0, std::max(0, m_voices - 1));
        if (to != m_selected) m_selected = to, m_param = 0;
        m_changed = true;
    } else if (m_buttonDown[kMain]) {
        if (can(kCanTempo)) m_actions.push_back({Action::Tempo, 0, delta});
    } else if (m_buttonDown[kGrid]) {
        if (can(kCanSwing)) m_actions.push_back({Action::Swing, 0, delta});
    } else if (m_buttonDown[kControl]) {
        if (can(kCanLevel)) m_actions.push_back({Action::Level, m_selected, delta});
    } else {
        m_actions.push_back({Action::Nudge, m_selected, delta});
    }
}

void Controller::button(int b, bool down) {
    if (b == kDuplicate) m_copyFrom = -1;
    if (!down) return;
    switch (b) {
        case kPadMode: m_steps = !m_steps; m_page = 0; break;
        case kRec: m_rec = !m_rec; break;
        case kStepLeft:
        case kStepRight: {
            const int d = b == kStepLeft ? -1 : 1;
            if (m_steps) m_actions.push_back({Action::Page, 0, d});
            else if (can(kCanPatterns)) m_actions.push_back({Action::PatternStep, 0, d});
            break;
        }
        case kPattern:
            if (m_buttonDown[kErase] && can(kCanClearAll)) m_actions.push_back({Action::ClearAll});
            break;
        case kF1:
        case kF2:
        case kF3:
            if (can(kCanFavourites)) m_actions.push_back({Action::Favourite, m_selected, b - kF1});
            break;
        case kView: if (can(kCanViews)) m_actions.push_back({Action::View}); break;
        case kPlay: m_actions.push_back({Action::Play}); break;
        case kRestart: m_actions.push_back({Action::Restart}); break;
        case kNavLeft: m_actions.push_back({Action::Param, 0, -1}); break;
        case kNavRight: m_actions.push_back({Action::Param, 0, 1}); break;
        case kGroup: m_actions.push_back({Action::Bank}); break;
        default: break;
    }
}

// The first press only asks; the same one again in time goes ahead.
bool Controller::confirmed(const Action& a, const std::string& what) {
    const bool again = !m_prompt.empty() && m_pending.kind == a.kind && m_pending.voice == a.voice &&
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
    switch (a.kind) {
        case Action::Mute: m_host.setMuted(a.voice, !m_host.muted(a.voice)); break;
        case Action::Solo: {
            if (m_features & kOwnSolo) {
                m_host.toggleSolo(a.voice);
                break;
            }
            const bool off = m_solo == a.voice;
            unsolo();
            if (off) break;
            const int n = m_host.voices();
            m_mutedBefore.assign(size_t(n), false);
            for (int v = 0; v < n; ++v) m_mutedBefore[size_t(v)] = m_host.muted(v);
            for (int v = 0; v < n; ++v) m_host.setMuted(v, v != a.voice);
            m_solo = a.voice;
            break;
        }
        case Action::Toggle:
            if (a.value < m_host.steps(a.voice))
                m_host.setStep(a.voice, a.value, !m_host.step(a.voice, a.value));
            break;
        case Action::Record: {
            const int at = m_host.playing() ? m_host.playhead(a.voice) : -1;
            if (at >= 0 && !m_host.step(a.voice, at)) m_host.setStep(a.voice, at, true);
            break;
        }
        case Action::Page: {
            const int last = std::max(0, (m_host.steps(selected) - 1) / kPads);
            std::lock_guard<std::mutex> lock(m_mutex);
            m_page = std::clamp(page + a.value, 0, last);
            break;
        }
        case Action::Play: m_host.setPlaying(!m_host.playing()); break;
        case Action::Restart: m_host.restart(); break;
        case Action::Nudge:
            if (param < m_host.params(a.voice)) m_host.nudge(a.voice, param, a.value);
            break;
        case Action::Param: {
            const int n = m_host.params(selected);
            std::lock_guard<std::mutex> lock(m_mutex);
            if (n > 0) m_param = ((param + a.value) % n + n) % n;
            break;
        }
        case Action::Favourite: {
            const int to = m_host.favourite(a.voice, a.value);
            std::lock_guard<std::mutex> lock(m_mutex);
            if (to >= 0) m_param = to;
            break;
        }
        case Action::Bank:
            if (m_host.banks() > 1) {
                unsolo();
                m_host.setBank((m_host.bank() + 1) % m_host.banks());
            }
            break;
        case Action::Pattern:
            if (a.value < m_host.patterns()) m_host.setPattern(a.value);
            break;
        case Action::PatternStep: {
            const int n = m_host.patterns();
            if (n > 1) m_host.setPattern(((m_host.pattern() + a.value) % n + n) % n);
            break;
        }
        case Action::Length: m_host.setLength(a.voice, a.value); break;
        case Action::Swing: m_readout = m_host.nudgeSwing(a.value); break;
        case Action::Tempo: m_readout = m_host.nudgeTempo(a.value); break;
        case Action::Level: m_readout = m_host.nudgeLevel(a.voice, a.value); break;
        case Action::View: m_host.nextView(); break;
        case Action::Kit:
            if (a.value < m_host.kits() && confirmed(a, "LOAD KIT " + std::to_string(a.value + 1) + "?"))
                m_host.loadKit(a.value);
            break;
        case Action::Erase:
            if (confirmed(a, "ERASE " + m_host.voiceName(a.voice) + "?")) m_host.clearVoice(a.voice);
            break;
        case Action::ClearAll:
            if (confirmed(a, "ERASE PATTERN?")) m_host.clearPattern();
            break;
        case Action::Copy: m_host.copyVoice(a.voice, a.value); break;
    }
}

std::vector<Report> Controller::poll() {
    const unsigned features = m_host.features();
    std::vector<Action> actions;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_features = features;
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
    bool steps, rec;
    Held mod;
    bool down[kButtons];
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_page = std::min(m_page, std::max(0, (length - 1) / kPads));
        page = m_page;
        param = m_param;
        steps = m_steps;
        rec = m_rec;
        mod = held();
        copyFrom = m_copyFrom;
        std::copy(std::begin(m_buttonDown), std::end(m_buttonDown), std::begin(down));
    }
    if (!down[kMain] && !down[kGrid] && !down[kControl]) m_readout.clear();

    Report lights = blankLights();
    const bool playing = m_host.playing();
    const int head = voices && playing ? m_host.playhead(selected) : -1;
    const bool byVoice = mod == Held::Mute || mod == Held::Solo || mod == Held::Erase ||
                         mod == Held::Duplicate || mod == Held::Select;
    const int patterns = can(kCanPatterns) ? std::min(m_host.patterns(), kPads) : 0;
    const int kits = can(kCanKits) ? std::min(m_host.kits(), kPads) : 0;
    for (int i = 0; i < kPads; ++i) {
        const int number = padToStep(i);
        Color c = kOff;
        if (mod == Held::Pattern) {
            if (number < patterns) c = number == m_host.pattern() ? kHead : kVoice;
        } else if (mod == Held::Grid) {
            if (can(kCanLength)) c = number < length ? kStepOn : kStepOff;
        } else if (mod == Held::Scene) {
            if (number < kits) c = kVoice;
        } else if (steps && !byVoice) {
            const int s = page * kPads + number;
            if (s < length) c = s == head ? kHead : m_host.step(selected, s) ? kStepOn : kStepOff;
        } else if (i < voices) {
            const bool solo = (m_features & kOwnSolo) ? m_host.soloed(i) : i == m_solo;
            c = i == copyFrom  ? kHead
                : m_host.muted(i) ? kMuted
                : mod == Held::Solo && solo ? kStepOn
                : i == selected ? kSelected
                                : kVoice;
        }
        setPad(lights, i, c);
    }
    // A button that does something glows; bright while it is on or held.
    auto button = [&](int b, bool usable, bool on) {
        lights[kButtonLights[b]] = !usable ? 0 : on ? kLightMax : kDim;
    };
    auto plain = [&](int b, bool usable) { button(b, usable, down[b]); };
    button(kPadMode, true, steps);
    button(kPlay, true, playing);
    button(kRec, true, rec);
    for (int b : {int(kRestart), int(kShift), int(kSelect), int(kMute), int(kSolo), int(kNav),
                  int(kNavLeft), int(kNavRight)})
        plain(b, true);
    for (int b : {int(kF1), int(kF2), int(kF3)}) plain(b, can(kCanFavourites));
    plain(kErase, can(kCanErase) || can(kCanClearAll));
    plain(kDuplicate, can(kCanCopy));
    plain(kPattern, can(kCanPatterns));
    plain(kGrid, can(kCanLength) || can(kCanSwing));
    plain(kScene, can(kCanKits));
    plain(kMain, can(kCanTempo));
    plain(kControl, can(kCanLevel));
    plain(kView, can(kCanViews));
    const bool turnsPattern = !steps && can(kCanPatterns);
    button(kStepLeft, turnsPattern || (steps && page > 0), down[kStepLeft]);
    button(kStepRight, turnsPattern || (steps && (page + 1) * kPads < length), down[kStepRight]);
    if (m_host.banks() > 1) {
        lights[kGroupLight] = 0;
        lights[kGroupLight + 1] = kDim;
        lights[kGroupLight + 2] = kDim;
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
    switch (mod) {
        case Held::Mute: hint("MUTE: HIT A PAD"); break;
        case Held::Solo: hint("SOLO: HIT A PAD"); break;
        case Held::Erase: hint("ERASE: HIT A PAD"); break;
        case Held::Duplicate: hint(copyFrom < 0 ? "COPY FROM?" : "COPY TO?"); break;
        case Held::Pattern: hint("PATTERN " + std::to_string(m_host.pattern() + 1)); break;
        case Held::Grid:
            hint(can(kCanLength) ? "LENGTH " + std::to_string(length) : "SWING",
                 m_readout.empty() ? "" : "SWING " + m_readout);
            break;
        case Held::Scene: hint("KIT: HIT A PAD"); break;
        default:
            if (down[kMain] && can(kCanTempo)) hint("TEMPO", m_readout);
            else if (down[kControl] && can(kCanLevel)) hint("LEVEL", m_readout);
    }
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
