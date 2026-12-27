// The Stream Deck +: the behaviour in drumpad.h, its reports and its screens.
// SPDX-License-Identifier: Unlicense
#include <algorithm>

#include "drumpad.h"
#include "deck_font.h"
#include "jpeg.h"

namespace opsl::drumpad {

using namespace deck;

namespace {

constexpr int kZoneWidth = kStripWidth / kDials;

struct Rgb {
    uint8_t r, g, b;
};
constexpr Rgb kBlack{0, 0, 0}, kWhite{255, 255, 255}, kDim{150, 150, 150}, kVoice{0, 40, 80},
    kSelected{0, 120, 255}, kMuted{110, 0, 0}, kStepOff{40, 40, 40}, kStepOn{235, 120, 0},
    kPlaying{0, 170, 60};

const Glyph& glyph(char c, const Face& face) {
    const int code = static_cast<unsigned char>(c);
    return face.glyphs[(code < 32 || code > 126 ? '?' : code) - 32];
}

int measure(const std::string& s, const Face& face) {
    int w = 0;
    for (const char c : s) w += glyph(c, face).advance;
    return w;
}

// How many characters of `s` fit in `width` pixels.
size_t fits(const std::string& s, const Face& face, int width) {
    size_t n = 0;
    for (int w = 0; n < s.size() && (w += glyph(s[n], face).advance) <= width;) ++n;
    return n;
}

struct Canvas {
    int width, height;
    std::vector<uint8_t> rgb;
    Canvas(int w, int h, Rgb fill) : width(w), height(h), rgb(size_t(w * h * 3)) {
        rect(0, 0, w, h, fill);
    }
    void rect(int x, int y, int w, int h, Rgb c) {
        for (int j = std::max(0, y); j < std::min(height, y + h); ++j)
            for (int i = std::max(0, x); i < std::min(width, x + w); ++i) {
                uint8_t* p = &rgb[size_t((j * width + i) * 3)];
                p[0] = c.r, p[1] = c.g, p[2] = c.b;
            }
    }
    // Centred in [x, x + w), cut to what fits.
    void text(int x, int y, int w, const std::string& s, const Face& face, Rgb c) {
        const std::string shown = s.substr(0, fits(s, face, w));
        x += (w - measure(shown, face)) / 2;
        for (const char ch : shown) {
            const Glyph& g = glyph(ch, face);
            const int stride = (g.advance + 1) / 2;
            for (int row = 0; row < face.height; ++row)
                for (int col = 0; col < g.advance; ++col) {
                    const uint8_t pair = face.coverage[g.at + row * stride + col / 2];
                    blend(x + col, y + row, c, col % 2 ? pair & 15 : pair >> 4);
                }
            x += g.advance;
        }
    }
    void blend(int x, int y, Rgb c, int cover) {  // cover 0..15
        if (!cover || x < 0 || y < 0 || x >= width || y >= height) return;
        uint8_t* p = &rgb[size_t((y * width + x) * 3)];
        const int ink[3] = {c.r, c.g, c.b};
        for (int i = 0; i < 3; ++i) p[i] = uint8_t(p[i] + (ink[i] - p[i]) * cover / 15);
    }
};

void le(Report& r, int v) { r.push_back(uint8_t(v)), r.push_back(uint8_t(v >> 8)); }

// An image in as many packets as it needs; `header` begins each one.
template <class Header>
void packets(std::vector<Report>& out, const Canvas& canvas, size_t headerSize, Header header) {
    const std::vector<uint8_t> image = jpeg::encode(canvas.rgb.data(), canvas.width, canvas.height);
    size_t at = 0;
    for (int page = 0; at < image.size(); ++page) {
        const size_t length = std::min(size_t(kPacket) - headerSize, image.size() - at);
        Report r = header(at + length == image.size(), int(length), page);
        r.insert(r.end(), image.begin() + long(at), image.begin() + long(at + length));
        r.resize(kPacket, 0);
        out.push_back(std::move(r));
        at += length;
    }
}

void sendKey(std::vector<Report>& out, int key, const Canvas& canvas) {
    packets(out, canvas, 8, [key](bool last, int length, int page) {
        Report r{uint8_t(kImageReport), uint8_t(kKeyImage), uint8_t(key), uint8_t(last)};
        le(r, length), le(r, page);
        return r;
    });
}

void sendZone(std::vector<Report>& out, int zone, const Canvas& canvas) {
    packets(out, canvas, 16, [zone](bool last, int length, int page) {
        Report r{uint8_t(kImageReport), uint8_t(kStripImage)};
        le(r, zone * kZoneWidth), le(r, 0), le(r, kZoneWidth), le(r, kStripHeight);
        r.push_back(uint8_t(last));
        le(r, page), le(r, length);
        r.push_back(0);
        return r;
    });
}

// What one key or one zone of the strip shows; its text is also how a change is seen.
struct Key {
    std::string label;
    Rgb background, ink;
    const Face* face;
    std::string signature() const {
        return label + '|' + std::to_string(background.r) + ',' + std::to_string(background.g) +
               ',' + std::to_string(background.b) + ',' + std::to_string(ink.r);
    }
};

int word(const uint8_t* data, int at) { return data[at] | data[at + 1] << 8; }

}  // namespace

void DeckController::feed(const uint8_t* data, size_t size) {
    if (size < 14 || data[0] != kReport) return;
    std::vector<int> hits;
    bool used;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const int type = data[1];
        if (type == kKeysMatchAt1) {
            for (int k = 0; k < kKeys; ++k) {
                const bool down = data[kKeyBits[k] / 8] & (1 << (kKeyBits[k] % 8));
                if (down && !m_keyDown[k]) {
                    if (m_steps) {
                        m_actions.push_back({Action::Toggle, m_selected, m_stepPage * kKeys + k});
                    } else if (const int v = m_voicePage * kKeys + k; v < m_voices) {
                        m_selected = v;
                        m_paramPage = 0;
                        hits.push_back(v);
                        m_changed = true;
                    }
                }
                m_keyDown[k] = down;
            }
        } else if (type == kTurnMatchAt1 && data[4] == kTurnMatchAt4) {
            for (int d = 0; d < kDials; ++d)
                if (const int delta = static_cast<int8_t>(data[kTurnOffset + d]); delta != 0)
                    m_actions.push_back(
                        {Action::Nudge, m_selected, delta, m_paramPage * kDials + d});
        } else if (type == kPushMatchAt1 && data[4] == kPushMatchAt4) {
            for (int d = 0; d < kDials; ++d) {
                const bool down = data[kPushBits[d] / 8] & (1 << (kPushBits[d] % 8));
                if (down && !m_pushDown[d]) {
                    m_changed = true;
                    if (d == 0) m_actions.push_back({Action::Play});
                    if (d == 1) m_steps = !m_steps, m_stepPage = 0;
                    if (d == 2) m_actions.push_back({Action::Mute, m_selected});
                    if (d == 3) m_actions.push_back({Action::NextVoice});
                }
                m_pushDown[d] = down;
            }
        } else if (type == kTouchMatchAt1) {
            const int touch = data[kTouchTypeOffset];
            if (touch == kTouchShort) m_actions.push_back({Action::ParamPage});
            if (touch == kTouchLong) m_actions.push_back({Action::Restart});
            if (touch == kTouchDrag) {
                // Swiping left brings the next page, as on a phone.
                const int from = word(data, kTouchXOffset), to = word(data, kTouchEndXOffset);
                m_actions.push_back({Action::Page, 0, to < from ? 1 : -1});
            }
        }
        used = !m_actions.empty() || m_changed;
        m_changed = false;
    }
    for (int voice : hits) hit(m_host, voice);
    if (used) m_host.wake();
}

std::vector<Report> DeckController::poll() {
    std::vector<Action> actions;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        actions.swap(m_actions);
    }
    // The host is called with the lock free: feed() must never wait on the app.
    for (const Action& a : actions) {
        int selected, voicePage, stepPage, paramPage;
        bool steps;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            selected = m_selected, voicePage = m_voicePage, stepPage = m_stepPage;
            paramPage = m_paramPage, steps = m_steps;
        }
        switch (a.kind) {
            case Action::Toggle:
                if (a.value < m_host.steps(a.voice))
                    m_host.setStep(a.voice, a.value, !m_host.step(a.voice, a.value));
                break;
            case Action::Page: {
                if (steps) {
                    const int last = std::max(0, (m_host.steps(selected) - 1) / kKeys);
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_stepPage = std::clamp(stepPage + a.value, 0, last);
                    break;
                }
                int voices = m_host.voices(), page = voicePage + a.value;
                const int pages = std::max(1, (voices + kKeys - 1) / kKeys);
                if (page < 0 || page >= pages) {
                    const int banks = m_host.banks();
                    if (banks < 2) break;
                    m_host.setBank((m_host.bank() + a.value + banks) % banks);
                    voices = m_host.voices();
                    page = a.value > 0 ? 0 : std::max(0, (voices - 1) / kKeys);
                }
                std::lock_guard<std::mutex> lock(m_mutex);
                m_voices = voices;
                m_voicePage = page;
                m_selected = page * kKeys;
                m_paramPage = 0;
                break;
            }
            case Action::Play: m_host.setPlaying(!m_host.playing()); break;
            case Action::Restart: m_host.restart(); break;
            case Action::Mute: m_host.setMuted(a.voice, !m_host.muted(a.voice)); break;
            case Action::NextVoice: {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_voices > 0) m_selected = (selected + 1) % m_voices;
                m_voicePage = m_selected / kKeys;
                m_paramPage = 0;
                break;
            }
            case Action::ParamPage: {
                const int pages = std::max(1, (m_host.params(selected) + kDials - 1) / kDials);
                std::lock_guard<std::mutex> lock(m_mutex);
                m_paramPage = (paramPage + 1) % pages;
                break;
            }
            case Action::Nudge:
                if (a.param < m_host.params(a.voice)) m_host.nudge(a.voice, a.param, a.value);
                break;
        }
    }

    const int voices = m_host.voices();
    int selected;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_voices = voices;
        m_selected = std::clamp(m_selected, 0, std::max(0, voices - 1));
        m_voicePage = std::clamp(m_voicePage, 0, std::max(0, (voices - 1) / kKeys));
        selected = m_selected;
    }
    const int length = voices ? m_host.steps(selected) : 0;
    int voicePage, stepPage, paramPage;
    bool steps;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stepPage = std::min(m_stepPage, std::max(0, (length - 1) / kKeys));
        voicePage = m_voicePage, stepPage = m_stepPage, paramPage = m_paramPage;
        steps = m_steps;
    }

    std::vector<Report> out;
    const bool playing = m_host.playing();
    const int head = voices && playing ? m_host.playhead(selected) : -1;
    for (int k = 0; k < kKeys; ++k) {
        Key key{"", kBlack, kWhite, &kLabel};
        if (steps) {
            const int s = stepPage * kKeys + k;
            if (s < length) {
                const bool on = m_host.step(selected, s);
                key = {std::to_string(s + 1), on ? kStepOn : kStepOff, kWhite, &kBig};
                if (s == head) key.background = kWhite, key.ink = kBlack;
            }
        } else if (const int v = voicePage * kKeys + k; v < voices) {
            key = {m_host.voiceName(v),
                   m_host.muted(v) ? kMuted : v == selected ? kSelected : kVoice, kWhite, &kLabel};
        }
        const std::string signature = key.signature();
        if (signature == m_keyShown[k]) continue;
        m_keyShown[k] = signature;
        Canvas canvas(kKeySize, kKeySize, key.background);
        // Up to two lines.
        const Face& face = *key.face;
        constexpr int kRoom = kKeySize - 8;
        size_t cut = fits(key.label, face, kRoom), next = cut;
        if (const size_t space = key.label.rfind(' ', cut);
            cut < key.label.size() && space != std::string::npos)
            cut = space, next = space + 1;  // between words where there are two
        const std::string first = key.label.substr(0, cut), second = key.label.substr(next);
        const int y = (kKeySize - face.height * (second.empty() ? 1 : 2)) / 2;
        canvas.text(4, y, kRoom, first, face, key.ink);
        canvas.text(4, y + face.height, kRoom, second, face, key.ink);
        sendKey(out, k, canvas);
    }

    const int params = voices ? m_host.params(selected) : 0;
    const bool muted = voices && m_host.muted(selected);
    const int perPage = kKeys;
    const int page = steps ? stepPage : voicePage;
    const int count = steps ? length : voices;
    const std::string heads[kDials] = {
        m_host.title(), voices ? m_host.voiceName(selected) : std::string(),
        std::string(steps ? "STEPS " : "VOICES ") + std::to_string(page * perPage + 1) + "-" +
            std::to_string(std::min(count, (page + 1) * perPage)),
        params > kDials ? "TAP " + std::to_string(paramPage + 1) + "/" +
                              std::to_string((params + kDials - 1) / kDials)
                        : std::string()};
    const std::string pushes[kDials] = {playing ? "STOP" : "PLAY", steps ? "VOICES" : "STEPS",
                                        muted ? "UNMUTE" : "MUTE", "NEXT"};
    const Rgb pushInk[kDials] = {playing ? kPlaying : kDim, steps ? kStepOn : kDim,
                                 muted ? Rgb{230, 60, 60} : kDim, kDim};
    for (int d = 0; d < kDials; ++d) {
        Param p;
        if (paramPage * kDials + d < params) p = m_host.param(selected, paramPage * kDials + d);
        const std::string signature =
            heads[d] + '|' + p.name + '|' + p.value + '|' + pushes[d] + std::to_string(pushInk[d].g);
        if (signature == m_zoneShown[d]) continue;
        m_zoneShown[d] = signature;
        Canvas canvas(kZoneWidth, kStripHeight, kBlack);
        canvas.text(4, 0, kZoneWidth - 8, heads[d], kSmall, kWhite);
        canvas.text(4, 21, kZoneWidth - 8, p.name, kSmall, kDim);
        canvas.text(4, 40, kZoneWidth - 8, p.value, kBig, kWhite);
        canvas.text(4, 78, kZoneWidth - 8, pushes[d], kSmall, pushInk[d]);
        sendZone(out, d, canvas);
    }
    return out;
}

void DeckController::attached() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_actions.clear();
    std::fill(std::begin(m_keyDown), std::end(m_keyDown), false);
    std::fill(std::begin(m_pushDown), std::end(m_pushDown), false);
    for (std::string& s : m_keyShown) s.clear();
    for (std::string& s : m_zoneShown) s.clear();
    m_host.wake();
}

std::vector<Report> DeckController::dark() const {
    std::vector<Report> out;
    const Canvas key(kKeySize, kKeySize, kBlack), zone(kZoneWidth, kStripHeight, kBlack);
    for (int k = 0; k < kKeys; ++k) sendKey(out, k, key);
    for (int d = 0; d < kDials; ++d) sendZone(out, d, zone);
    return out;
}

}  // namespace opsl::drumpad
