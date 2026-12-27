// The unit on macOS, through IOHIDManager on a run loop of its own.
// SPDX-License-Identifier: Unlicense
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>

#include <atomic>
#include <cstdio>
#include <thread>

#include "drumpad.h"
#include "launchkey.h"

namespace opsl::drumpad {

struct Device::Impl {
    Panel& controller;
    std::atomic<bool> run{false}, open{false};
    std::mutex mutex;  // device, for writers against removal
    IOHIDDeviceRef device = nullptr;
    uint8_t buffer[512] = {};
    std::thread thread;

    explicit Impl(Panel& c) : controller(c) {}

    void write(const std::vector<Report>& reports) {
        std::lock_guard<std::mutex> lock(mutex);
        for (const Report& r : reports)
            if (device && IOHIDDeviceSetReport(device, kIOHIDReportTypeOutput, r[0], r.data(),
                                               CFIndex(r.size())) != kIOReturnSuccess)
                return;
    }

    static void input(void* context, IOReturn, void*, IOHIDReportType, uint32_t, uint8_t* report,
                      CFIndex length) {
        static_cast<Impl*>(context)->controller.feed(report, size_t(length));
    }

    static void matched(void* context, IOReturn, void*, IOHIDDeviceRef d) {
        auto* self = static_cast<Impl*>(context);
        if (self->device) return;  // one unit
        if (IOHIDDeviceOpen(d, kIOHIDOptionsTypeNone) != kIOReturnSuccess) {
            std::fprintf(stderr, "drumpad: cannot open the %s\n", self->controller.name());
            return;
        }
        self->controller.attached();
        IOHIDDeviceRegisterInputReportCallback(d, self->buffer, sizeof self->buffer, input, self);
        std::lock_guard<std::mutex> lock(self->mutex);
        CFRetain(d);
        self->device = d;
        self->open = true;
    }

    static void removed(void* context, IOReturn, void*, IOHIDDeviceRef d) {
        auto* self = static_cast<Impl*>(context);
        std::lock_guard<std::mutex> lock(self->mutex);
        if (d != self->device) return;
        self->open = false;
        CFRelease(self->device);
        self->device = nullptr;
    }

    void loop() {
        IOHIDManagerRef manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
        const int ids[2] = {controller.vendorId(), controller.productId()};
        const void* keys[2] = {CFSTR(kIOHIDVendorIDKey), CFSTR(kIOHIDProductIDKey)};
        CFNumberRef numbers[2] = {CFNumberCreate(nullptr, kCFNumberIntType, &ids[0]),
                                  CFNumberCreate(nullptr, kCFNumberIntType, &ids[1])};
        CFDictionaryRef match = CFDictionaryCreate(
            nullptr, keys, reinterpret_cast<const void**>(numbers), 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        IOHIDManagerSetDeviceMatching(manager, match);
        IOHIDManagerRegisterDeviceMatchingCallback(manager, matched, this);
        IOHIDManagerRegisterDeviceRemovalCallback(manager, removed, this);
        IOHIDManagerScheduleWithRunLoop(manager, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        while (run) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        write(controller.dark());
        {
            std::lock_guard<std::mutex> lock(mutex);
            open = false;
            if (device) {
                IOHIDDeviceClose(device, kIOHIDOptionsTypeNone);
                CFRelease(device);
                device = nullptr;
            }
        }
        IOHIDManagerUnscheduleFromRunLoop(manager, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        CFRelease(match);
        CFRelease(numbers[0]);
        CFRelease(numbers[1]);
        CFRelease(manager);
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
