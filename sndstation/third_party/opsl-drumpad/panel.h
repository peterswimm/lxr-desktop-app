// One kind of unit's behaviour, with no I/O: bytes in from the unit, bytes out.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace opsl::drumpad {

// One message for the unit: a HID report, its first byte the report id, or one
// MIDI message.
using Report = std::vector<uint8_t>;

class Panel {
public:
    virtual ~Panel() = default;
    // A HID unit is found by these; a MIDI unit, by its port's name (midi.h).
    virtual int vendorId() const { return 0; }
    virtual int productId() const { return 0; }
    virtual const char* name() const = 0;
    // From the reader thread: one HID input report, or MIDI bytes as they come.
    virtual void feed(const uint8_t* data, size_t size) = 0;
    // App thread: apply what the panel asked for, then return the messages that
    // bring the unit's lights and screen up to date (only those that changed).
    virtual std::vector<Report> poll() = 0;
    // A unit was plugged in: nothing is held, everything needs sending.
    virtual void attached() = 0;
    // The messages that turn every light and the screen off, and give the unit
    // back.
    virtual std::vector<Report> dark() const = 0;
    // Held around the host's trigger, so that two units never call it at once.
    void shareTriggers(std::mutex* m) { m_triggers = m; }

protected:
    template <class Host>
    void hit(Host& host, int voice) {
        std::unique_lock<std::mutex> lock;
        if (m_triggers) lock = std::unique_lock<std::mutex>(*m_triggers);
        host.trigger(voice);
    }

private:
    std::mutex* m_triggers = nullptr;
};

}  // namespace opsl::drumpad
