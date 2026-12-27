// The behaviour described in drumpad.h, and the Mikro's reports in and out.
// SPDX-License-Identifier: Unlicense
#include "drumpad.h"

#include <algorithm>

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

void Controller::feed(const uint8_t* data, size_t size) {
    if (size == 0) return;
    std::vector<int> hits;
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
                m_actions.push_back({Action::Nudge, m_selected, delta});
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
                    const int before = m_selected;
                    pad(i);
                    if (!m_steps && !m_shift && !m_mute && i < m_voices) hits.push_back(i);
                    if (m_selected != before) m_param = 0;
                } else if (m_padDown[i] && raw < kPadRelease) {
                    m_padDown[i] = false;
                }
            }
        }
    }
    for (int voice : hits) m_host.trigger(voice);
}

void Controller::pad(int i) {
    if (m_steps && !m_shift && !m_mute) {
        m_actions.push_back({Action::Toggle, m_selected, m_page * kPads + padToStep(i)});
        return;
    }
    if (i >= m_voices) return;
    if (m_mute)
        m_actions.push_back({Action::Mute, i, 0});
    else
        m_selected = i;
}

void Controller::button(int b, bool down) {
    if (b == kShift) m_shift = down;
    if (b == kMute) m_mute = down;
    if (!down) return;
    switch (b) {
        case kPadMode: m_steps = !m_steps; m_page = 0; break;
        case kStepLeft: if (m_steps) m_actions.push_back({Action::Page, 0, -1}); break;
        case kStepRight: if (m_steps) m_actions.push_back({Action::Page, 0, 1}); break;
        case kPlay: m_actions.push_back({Action::Play}); break;
        case kRestart: m_actions.push_back({Action::Restart}); break;
        case kNavLeft: m_actions.push_back({Action::Param, 0, -1}); break;
        case kNavRight: m_actions.push_back({Action::Param, 0, 1}); break;
        case kGroup: m_actions.push_back({Action::Bank}); break;
        default: break;
    }
}

std::vector<Report> Controller::poll() {
    std::vector<Action> actions;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        actions.swap(m_actions);
    }
    // The host is called with the lock free: feed() must never wait on the app.
    for (const Action& a : actions) {
        int selected, page, param;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            selected = m_selected;
            page = m_page;
            param = m_param;
        }
        switch (a.kind) {
            case Action::Mute:
                m_host.setMuted(a.voice, !m_host.muted(a.voice));
                break;
            case Action::Toggle:
                if (a.value < m_host.steps(a.voice))
                    m_host.setStep(a.voice, a.value, !m_host.step(a.voice, a.value));
                break;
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
                if (n > 0) m_param = (param + a.value + n) % n;
                break;
            }
            case Action::Bank:
                if (m_host.banks() > 1) m_host.setBank((m_host.bank() + 1) % m_host.banks());
                break;
        }
    }

    const int voices = std::min(m_host.voices(), kPads);
    int selected;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_voices = voices;
        m_selected = std::clamp(m_selected, 0, std::max(0, voices - 1));
        selected = m_selected;
    }
    const int length = voices ? m_host.steps(selected) : 0;
    int page, param;
    bool steps, mute;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_page = std::min(m_page, std::max(0, (length - 1) / kPads));
        page = m_page;
        param = m_param;
        steps = m_steps;
        mute = m_mute;
    }

    Report lights = blankLights();
    const int head = voices && m_host.playing() ? m_host.playhead(selected) : -1;
    for (int i = 0; i < kPads; ++i) {
        Color c = kOff;
        if (steps) {
            const int s = page * kPads + padToStep(i);
            if (s < length) c = s == head ? kHead : m_host.step(selected, s) ? kStepOn : kStepOff;
        } else if (i < voices) {
            c = m_host.muted(i) ? kMuted : i == selected ? kSelected : kVoice;
        }
        setPad(lights, i, c);
    }
    auto button = [&](int b, bool on) { lights[kButtonLights[b]] = on ? kLightMax : 0; };
    button(kPadMode, steps);
    button(kPlay, m_host.playing());
    button(kMute, mute);
    button(kStepLeft, steps && page > 0);
    button(kStepRight, steps && (page + 1) * kPads < length);

    std::string lines[4];
    lines[0] = m_host.title();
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
                       std::to_string(std::min(length, (page + 1) * kPads));
        }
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
    m_shift = m_mute = false;
    std::fill(std::begin(m_padDown), std::end(m_padDown), false);
    std::fill(std::begin(m_buttonDown), std::end(m_buttonDown), false);
    m_encoder = -1;
    m_lights.clear();
    m_screen.clear();
}

std::vector<Report> Controller::dark() {
    const std::string lines[4];
    std::vector<Report> out = screen(lines);
    out.push_back(blankLights());
    return out;
}

}  // namespace opsl::drumpad
