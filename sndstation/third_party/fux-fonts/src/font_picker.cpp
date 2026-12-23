#include <fux/font_picker.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <sndstation/buttons.h>
#include <sndstation/gfx.h>
#include <sndstation/theme.h>

#include <algorithm>
#include <cstdio>

namespace fux::fonts {

namespace gfx = sndstation::gfx;

namespace {
constexpr const char* kSample = "Aa Bb Qq 0123456789";
}

struct Picker::Preview {
    TTF_Font* font = nullptr;
    SDL_Texture* tex = nullptr;
    std::string file;
    int w = 0, h = 0, room = 0;
};

Picker::Picker() : m_preview(std::make_unique<Preview>()) {}

Picker::~Picker() { dropPreview(); }

bool Picker::previewFits() const { return m_preview->tex && m_preview->w <= m_preview->room; }

void Picker::open(std::vector<Family> families, const std::string& current) {
    m_families = std::move(families);
    m_current = current.empty() ? std::string(kAtkinson) : current;
    m_row = 0;
    for (int i = 0; i < count(); ++i)
        if (at(i).name == m_current) m_row = i;
    m_top = std::max(0, std::min(m_row - kRows / 2, count() - kRows));
    m_open = !m_families.empty();
}

void Picker::close() {
    m_open = false;
    dropPreview();
}

Picker::Action Picker::key(Key k) {
    if (!m_open) return Action::None;
    const int n = count();
    switch (k) {
        case Key::Up: m_row = (m_row + n - 1) % n; break;
        case Key::Down: m_row = (m_row + 1) % n; break;
        case Key::Back: close(); return Action::Closed;
        case Key::Do: close(); return Action::Chose;
    }
    if (m_row < m_top) m_top = m_row;
    if (m_row >= m_top + kRows) m_top = m_row - kRows + 1;
    return Action::None;
}

void Picker::dropPreview() {
    Preview& p = *m_preview;
    if (p.tex) SDL_DestroyTexture(p.tex);
    if (p.font) {
        TTF_CloseFont(p.font);
        TTF_Quit();  // the Init that opened it
    }
    p = Preview{};
}

void Picker::draw(SDL_Renderer* r) {
    if (!m_open) return;
    using namespace sndstation::theme;
    const int pitch = su(40), shown = std::min(kRows, count());
    const int head = su(40), sample = su(64), foot = su(32);
    const int h = su(12) + head + shown * pitch + sample + foot, y0 = (SCREEN_H - h) / 2;
    const int x0 = su(72), w = SCREEN_W - 2 * x0;
    gfx::fillRect(r, {x0, y0, w, h}, bg0);
    gfx::textMid(r, gfx::Font::LabelBold, "Font", x0 + su(24), y0 + su(6) + head / 2, txt0);
    char where[32];
    std::snprintf(where, sizeof where, "%d of %d", m_row + 1, count());
    gfx::textMid(r, gfx::Font::Small, where, x0 + w - su(24), y0 + su(6) + head / 2, txt2, 1);

    for (int i = 0; i < shown; ++i) {
        const int idx = m_top + i;
        const bool on = idx == m_row, inUse = at(idx).name == m_current;
        const int y = y0 + su(6) + head + i * pitch;
        gfx::fillRect(r, {x0 + su(12), y, w - su(24), pitch - su(4)}, on ? bg2 : bg1);
        const int cy = y + (pitch - su(4)) / 2;
        if (inUse) gfx::disc(r, float(x0 + su(36)), float(cy), float(su(on ? 9 : 6)), accL);
        else if (on) gfx::disc(r, float(x0 + su(36)), float(cy), float(su(5)), txt2);
        gfx::textMid(r, gfx::Font::Label, at(idx).name, x0 + su(56), cy, on ? txt0 : txt1);
        if (inUse) gfx::textMid(r, gfx::Font::Small, "in use", x0 + w - su(28), cy, txt2, 1);
    }

    // The highlighted family, in its own face.
    const int sy = y0 + su(6) + head + shown * pitch;
    const std::string& file = chosen().faces.sans;
    Preview& pv = *m_preview;
    if (file != pv.file) {
        dropPreview();
        if (TTF_Init() == 0) {
            // As large as the panel's width allows: a wide face is opened
            // smaller rather than cut off.
            const int room = pv.room = w - su(48);
            int size = su(26), tw = 0;
            pv.font = TTF_OpenFont(file.c_str(), size);
            if (pv.font && TTF_SizeUTF8(pv.font, kSample, &tw, nullptr) == 0 && tw > room && room > 0) {
                TTF_CloseFont(pv.font);
                size = std::max(1, size * room / tw);
                pv.font = TTF_OpenFont(file.c_str(), size);
            }
            if (!pv.font) TTF_Quit();
        }
        if (pv.font) {
            SDL_Surface* s = TTF_RenderUTF8_Blended(pv.font, kSample, txt0);
            if (s) {
                pv.tex = SDL_CreateTextureFromSurface(r, s);
                pv.w = s->w;
                pv.h = s->h;
                SDL_FreeSurface(s);
            }
        }
        pv.file = file;
    }
    if (pv.tex) {
        const int pw = std::min(pv.w, w - su(48));
        SDL_Rect src{0, 0, pw, pv.h}, dst{x0 + su(24), sy + (sample - pv.h) / 2, pw, pv.h};
        SDL_RenderCopy(r, pv.tex, &src, &dst);
    } else {
        gfx::textMid(r, gfx::Font::Small, "(this face will not open)", x0 + su(24), sy + sample / 2, txt2);
    }

    const std::string keys = std::string(sndstation::pad::label(sndstation::pad::East)) + "  use      " +
                             sndstation::pad::label(sndstation::pad::South) + "  back";
    gfx::textMid(r, gfx::Font::Small, keys, x0 + su(24), sy + sample + foot / 2 - su(4), txt1);
}

}  // namespace fux::fonts
