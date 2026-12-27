// The unit on Linux, through hidraw: looked for once a second while absent.
// SPDX-License-Identifier: Unlicense
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include "drumpad.h"
#include "launchkey.h"

namespace opsl::drumpad {

namespace {

std::string findNode(int vendor, int product) {
    char wanted[40];
    std::snprintf(wanted, sizeof wanted, ":%08X:%08X", unsigned(vendor), unsigned(product));
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/hidraw", ec)) {
        std::ifstream in(entry.path() / "device" / "uevent");
        for (std::string line; std::getline(in, line);)
            if (line.rfind("HID_ID=", 0) == 0 && line.find(wanted) != std::string::npos)
                return "/dev/" + entry.path().filename().string();
    }
    return {};
}

}  // namespace

struct Device::Impl {
    Panel& controller;
    std::atomic<bool> run{false}, open{false};
    std::mutex mutex;  // fd, for writers against the reader closing it
    int fd = -1;
    std::thread thread;

    explicit Impl(Panel& c) : controller(c) {}

    void write(const std::vector<Report>& reports) {
        std::lock_guard<std::mutex> lock(mutex);
        for (const Report& r : reports)
            if (fd >= 0 && ::write(fd, r.data(), r.size()) < 0) return;  // the reader notices
    }

    void loop() {
        bool refused = false;
        while (run) {
            const std::string node = findNode(controller.vendorId(), controller.productId());
            const int f = node.empty() ? -1 : ::open(node.c_str(), O_RDWR | O_CLOEXEC);
            if (f < 0) {
                if (!node.empty() && !refused) {
                    std::fprintf(stderr, "drumpad: cannot open %s: %s\n", node.c_str(),
                                 std::strerror(errno));
                    refused = true;
                }
                for (int i = 0; i < 10 && run; ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            controller.attached();
            {
                std::lock_guard<std::mutex> lock(mutex);
                fd = f;
            }
            open = true;
            uint8_t buffer[512];
            while (run) {
                pollfd p{f, POLLIN, 0};
                if (::poll(&p, 1, 100) <= 0) continue;
                if (p.revents & (POLLERR | POLLHUP)) break;
                const ssize_t n = ::read(f, buffer, sizeof buffer);
                if (n <= 0) break;
                controller.feed(buffer, size_t(n));
            }
            if (!run) write(controller.dark());
            open = false;
            std::lock_guard<std::mutex> lock(mutex);
            ::close(f);
            fd = -1;
        }
    }
};

Device::Device(DrumHost& host)
    : m_controller(host),
      m_deck(host),
      m_launchkey(new LaunchkeyController(host)),
      m_impl(new Impl(m_controller)),
      m_deckImpl(new Impl(m_deck)),
      m_midi(new MidiUnit(*m_launchkey, launchkey::dawPort())) {
    m_controller.shareTriggers(&m_triggers);
    m_deck.shareTriggers(&m_triggers);
    m_launchkey->shareTriggers(&m_triggers);
    m_controller.shareSolo(&m_solo);
    m_launchkey->shareSolo(&m_solo);
}
Device::~Device() { stop(); }

void Device::start() {
    for (Impl* unit : {m_impl.get(), m_deckImpl.get()})
        if (!unit->run.exchange(true)) unit->thread = std::thread([unit] { unit->loop(); });
    m_midi->start();
}

void Device::stop() {
    for (Impl* unit : {m_impl.get(), m_deckImpl.get()})
        if (unit->run.exchange(false)) unit->thread.join();
    m_midi->stop();
}

bool Device::connected() const { return m_impl->open || m_deckImpl->open || m_midi->connected(); }

void Device::poll() {
    for (Impl* unit : {m_impl.get(), m_deckImpl.get()})
        if (unit->open) unit->write(unit->controller.poll());
    m_midi->poll();
}

}  // namespace opsl::drumpad
