// midi.h on Linux, through /dev/snd with the kernel's own header, no libasound:
// looked for once a second while absent.
// SPDX-License-Identifier: Unlicense
#include <fcntl.h>
#include <poll.h>
#include <sound/asound.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

#include "midi.h"

namespace opsl::drumpad {

bool portHas(const std::string& text, const std::string& word) {
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    return std::search(text.begin(), text.end(), word.begin(), word.end(), same) != text.end();
}

namespace {

struct Node {
    int card = -1, device = 0, subdevice = 0;
    explicit operator bool() const { return card >= 0; }
};

template <size_t N>
std::string text(const unsigned char (&field)[N]) {
    const char* s = reinterpret_cast<const char*>(field);
    return std::string(s, strnlen(s, N));
}

// The wanted port of the wanted unit on one card's control node.
Node onCard(int ctl, int card, const PortName& wanted) {
    snd_ctl_card_info about{};
    if (::ioctl(ctl, SNDRV_CTL_IOCTL_CARD_INFO, &about) < 0) return {};
    const std::string unit = text(about.name);
    for (const std::string& word : wanted.unit)
        if (!portHas(unit, word)) return {};
    for (int device = -1; ::ioctl(ctl, SNDRV_CTL_IOCTL_RAWMIDI_NEXT_DEVICE, &device) == 0 && device >= 0;) {
        unsigned count = 1;
        for (unsigned sub = 0; sub < count; ++sub) {
            snd_rawmidi_info info{};
            info.device = unsigned(device);
            info.subdevice = sub;
            info.stream = SNDRV_RAWMIDI_STREAM_INPUT;
            if (::ioctl(ctl, SNDRV_CTL_IOCTL_RAWMIDI_INFO, &info) < 0) break;
            count = info.subdevices_count;
            const std::string port = text(info.subname);
            if (portHas(port, wanted.port)) return {card, device, int(sub)};
        }
        // Names that are cut short or generic: the unit's two ports in order.
        if (count == 2 && wanted.index < 2) return {card, device, wanted.index};
    }
    return {};
}

// The port, opened both ways; -1 and errno if there is none to open.
int openPort(const PortName& wanted, std::string& path) {
    for (int card = 0; card < 32; ++card) {
        char control[32];
        std::snprintf(control, sizeof control, "/dev/snd/controlC%d", card);
        const int ctl = ::open(control, O_RDWR | O_CLOEXEC);
        if (ctl < 0) continue;
        const Node node = onCard(ctl, card, wanted);
        if (!node) {
            ::close(ctl);
            continue;
        }
        char name[40];
        std::snprintf(name, sizeof name, "/dev/snd/midiC%dD%d", node.card, node.device);
        path = name;
        int sub = node.subdevice;
        ::ioctl(ctl, SNDRV_CTL_IOCTL_RAWMIDI_PREFER_SUBDEVICE, &sub);
        int fd = ::open(name, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        ::close(ctl);
        if (fd < 0) return -1;
        // With the port taken the kernel gives another of the unit's: not that.
        snd_rawmidi_info got{};
        got.stream = SNDRV_RAWMIDI_STREAM_OUTPUT;
        if (::ioctl(fd, SNDRV_RAWMIDI_IOCTL_INFO, &got) < 0 || int(got.subdevice) != node.subdevice) {
            ::close(fd);
            errno = EBUSY;
            return -1;
        }
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) & ~O_NONBLOCK);  // writes wait
        return fd;
    }
    errno = ENOENT;
    return -1;
}

}  // namespace

struct MidiUnit::Impl {
    Panel& panel;
    PortName wanted;
    std::atomic<bool> run{false}, open{false};
    std::mutex mutex;  // fd, for writers against the reader closing it
    int fd = -1;
    std::thread thread;

    Impl(Panel& p, PortName n) : panel(p), wanted(std::move(n)) {}

    void write(const std::vector<Report>& messages) {
        std::lock_guard<std::mutex> lock(mutex);
        for (const Report& m : messages)
            for (size_t at = 0; fd >= 0 && at < m.size();) {
                const ssize_t n = ::write(fd, m.data() + at, m.size() - at);
                if (n <= 0) return;  // the reader notices
                at += size_t(n);
            }
    }

    void loop() {
        bool refused = false;
        while (run) {
            std::string path;
            const int f = openPort(wanted, path);
            if (f < 0) {
                if (errno != ENOENT && !refused) {
                    std::fprintf(stderr, "drumpad: cannot open %s: %s\n", path.c_str(), std::strerror(errno));
                    refused = true;
                }
                for (int i = 0; i < 10 && run; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            panel.attached();
            {
                std::lock_guard<std::mutex> lock(mutex);
                fd = f;
            }
            open = true;
            uint8_t buffer[256];
            while (run) {
                pollfd p{f, POLLIN, 0};
                if (::poll(&p, 1, 100) <= 0) continue;
                if (p.revents & (POLLERR | POLLHUP)) break;
                const ssize_t n = ::read(f, buffer, sizeof buffer);
                if (n <= 0) break;
                panel.feed(buffer, size_t(n));
            }
            if (!run) write(panel.dark());
            open = false;
            std::lock_guard<std::mutex> lock(mutex);
            ::close(f);
            fd = -1;
        }
    }
};

MidiUnit::MidiUnit(Panel& panel, PortName name) : m_impl(new Impl(panel, std::move(name))) {}
MidiUnit::~MidiUnit() { stop(); }

void MidiUnit::start() {
    Impl* unit = m_impl.get();
    if (!unit->run.exchange(true)) unit->thread = std::thread([unit] { unit->loop(); });
}

void MidiUnit::stop() {
    if (m_impl->run.exchange(false)) m_impl->thread.join();
}

bool MidiUnit::connected() const { return m_impl->open; }

void MidiUnit::poll() {
    if (m_impl->open) m_impl->write(m_impl->panel.poll());
}

}  // namespace opsl::drumpad
