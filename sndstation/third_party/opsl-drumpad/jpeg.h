// A small baseline JPEG writer for the Stream Deck's screens: RGB in, no
// chroma subsampling, fixed quantisation, Huffman codes of one length each
// (the file states its own tables, so any decoder reads them).
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace opsl::jpeg {

class Writer {
public:
    std::vector<uint8_t> out;
    void byte(int v) { out.push_back(uint8_t(v)); }
    void word(int v) { byte(v >> 8), byte(v & 255); }
    void bits(int code, int length) {
        for (int i = length - 1; i >= 0; --i) {
            m_acc = m_acc << 1 | ((code >> i) & 1);
            if (++m_count == 8) emit();
        }
    }
    void flush() {
        while (m_count) bits(1, 1);
    }

private:
    void emit() {
        byte(m_acc);
        if (m_acc == 0xff) byte(0);
        m_acc = m_count = 0;
    }
    int m_acc = 0, m_count = 0;
};

// rgb holds width * height * 3 bytes, rows from the top.
inline std::vector<uint8_t> encode(const uint8_t* rgb, int width, int height) {
    constexpr int kQuant = 4;
    int zigzag[64], n = 0;
    for (int sum = 0; sum < 15; ++sum)
        for (int i = 0; i <= sum; ++i) {
            const int y = sum % 2 ? i : sum - i, x = sum - y;
            if (x < 8 && y < 8) zigzag[n++] = y * 8 + x;
        }
    // AC symbols: end of block, sixteen zeros, then run and size. 8 bits each.
    std::vector<int> ac{0x00, 0xf0};
    for (int run = 0; run < 16; ++run)
        for (int size = 1; size <= 10; ++size) ac.push_back(run << 4 | size);
    int acCode[256] = {};
    for (size_t i = 0; i < ac.size(); ++i) acCode[ac[i]] = int(i);
    float cosine[8][8];
    for (int u = 0; u < 8; ++u)
        for (int x = 0; x < 8; ++x)
            cosine[u][x] = float((u ? 0.5 : std::sqrt(0.125)) *
                                 std::cos((2 * x + 1) * u * 3.14159265358979323846 / 16));

    Writer w;
    w.word(0xffd8);
    w.word(0xffdb), w.word(67), w.byte(0);
    for (int i = 0; i < 64; ++i) w.byte(kQuant);
    w.word(0xffc0), w.word(17), w.byte(8), w.word(height), w.word(width), w.byte(3);
    for (int c = 1; c <= 3; ++c) w.byte(c), w.byte(0x11), w.byte(0);
    // DC: 12 sizes, 4 bits each. AC: the symbols above, 8 bits each.
    w.word(0xffc4), w.word(2 + 17 + 12), w.byte(0x00);
    for (int length = 1; length <= 16; ++length) w.byte(length == 4 ? 12 : 0);
    for (int size = 0; size < 12; ++size) w.byte(size);
    w.word(0xffc4), w.word(2 + 17 + int(ac.size())), w.byte(0x10);
    for (int length = 1; length <= 16; ++length) w.byte(length == 8 ? int(ac.size()) : 0);
    for (int symbol : ac) w.byte(symbol);
    w.word(0xffda), w.word(12), w.byte(3);
    for (int c = 1; c <= 3; ++c) w.byte(c), w.byte(0);
    w.byte(0), w.byte(63), w.byte(0);

    auto size = [](int v) {
        int s = 0;
        for (v = v < 0 ? -v : v; v; v >>= 1) ++s;
        return s;
    };
    auto value = [&w](int v, int s) { w.bits(v < 0 ? v + (1 << s) - 1 : v, s); };
    int previous[3] = {};
    for (int top = 0; top < height; top += 8)
        for (int left = 0; left < width; left += 8) {
            float block[3][64];
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) {
                    const int px = left + x < width ? left + x : width - 1;
                    const int py = top + y < height ? top + y : height - 1;
                    const uint8_t* p = rgb + (py * width + px) * 3;
                    const float r = p[0], g = p[1], b = p[2];
                    block[0][y * 8 + x] = 0.299f * r + 0.587f * g + 0.114f * b - 128;
                    block[1][y * 8 + x] = -0.168736f * r - 0.331264f * g + 0.5f * b;
                    block[2][y * 8 + x] = 0.5f * r - 0.418688f * g - 0.081312f * b;
                }
            for (int c = 0; c < 3; ++c) {
                float rows[64];
                for (int y = 0; y < 8; ++y)
                    for (int u = 0; u < 8; ++u) {
                        float s = 0;
                        for (int x = 0; x < 8; ++x) s += block[c][y * 8 + x] * cosine[u][x];
                        rows[y * 8 + u] = s;
                    }
                int q[64];
                for (int v = 0; v < 8; ++v)
                    for (int u = 0; u < 8; ++u) {
                        float s = 0;
                        for (int y = 0; y < 8; ++y) s += rows[y * 8 + u] * cosine[v][y];
                        q[v * 8 + u] = int(std::lround(s / kQuant));
                    }
                const int diff = q[0] - previous[c];
                previous[c] = q[0];
                w.bits(size(diff), 4);
                value(diff, size(diff));
                int zeros = 0;
                for (int i = 1; i < 64; ++i) {
                    const int v = q[zigzag[i]];
                    if (!v) {
                        ++zeros;
                        continue;
                    }
                    for (; zeros > 15; zeros -= 16) w.bits(acCode[0xf0], 8);
                    w.bits(acCode[zeros << 4 | size(v)], 8);
                    value(v, size(v));
                    zeros = 0;
                }
                if (zeros) w.bits(acCode[0x00], 8);
            }
        }
    w.flush();
    w.word(0xffd9);
    return w.out;
}

}  // namespace opsl::jpeg
