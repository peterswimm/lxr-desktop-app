// midi.h on macOS, through CoreMIDI, on a run loop of its own.
// SPDX-License-Identifier: Unlicense
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <thread>

#include "midi.h"

namespace opsl::drumpad {

bool portHas(const std::string& text, const std::string& word) {
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    return std::search(text.begin(), text.end(), word.begin(), word.end(), same) != text.end();
}

struct MidiUnit::Impl {
    Panel& panel;
    PortName wanted;
    std::atomic<bool> run{false}, open{false}, changed{false};
    std::mutex mutex;  // out and destination, for writers against removal
    MIDIPortRef in = 0, out = 0;
    MIDIEndpointRef source = 0, destination = 0;
    std::thread thread;

    Impl(Panel& p, PortName n) : panel(p), wanted(std::move(n)) {}

    bool matches(MIDIEndpointRef e) const {
        SInt32 offline = 0;
        if (MIDIObjectGetIntegerProperty(e, kMIDIPropertyOffline, &offline) == noErr && offline) return false;
        CFStringRef name = nullptr;
        if (MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &name) != noErr || !name) return false;
        char text[256] = {};
        CFStringGetCString(name, text, sizeof text, kCFStringEncodingUTF8);
        CFRelease(name);
        for (const std::string& word : wanted.unit)
            if (!portHas(text, word)) return false;
        return portHas(text, wanted.port);
    }

    // The unit's port among the sources or the destinations: `known` if it is
    // still there, else the first that matches, else 0.
    MIDIEndpointRef find(bool sources, MIDIEndpointRef known) const {
        MIDIEndpointRef found = 0;
        const ItemCount n = sources ? MIDIGetNumberOfSources() : MIDIGetNumberOfDestinations();
        for (ItemCount i = 0; i < n; ++i) {
            const MIDIEndpointRef e = sources ? MIDIGetSource(i) : MIDIGetDestination(i);
            if (!matches(e)) continue;
            if (e == known) return e;
            if (!found) found = e;
        }
        return found;
    }

    void write(const std::vector<Report>& messages) {
        std::lock_guard<std::mutex> lock(mutex);
        for (const Report& m : messages) {
            if (!destination) return;
            alignas(MIDIPacketList) Byte buffer[512];
            auto* list = reinterpret_cast<MIDIPacketList*>(buffer);
            MIDIPacket* packet = MIDIPacketListInit(list);
            if (!MIDIPacketListAdd(list, sizeof buffer, packet, 0, ByteCount(m.size()), m.data())) continue;
            if (MIDISend(out, destination, list) != noErr) return;
        }
    }

    static void input(const MIDIPacketList* list, void* context, void*) {
        auto* self = static_cast<Impl*>(context);
        const MIDIPacket* packet = list->packet;
        for (UInt32 i = 0; i < list->numPackets; ++i) {
            self->panel.feed(packet->data, packet->length);
            packet = MIDIPacketNext(packet);
        }
    }

    // A replug between two looks leaves a port of the same name: take it anew.
    static void notified(const MIDINotification* note, void* context) {
        if (note->messageID != kMIDIMsgObjectRemoved) return;
        auto* self = static_cast<Impl*>(context);
        const auto* gone = reinterpret_cast<const MIDIObjectAddRemoveNotification*>(note);
        if (gone->child == self->source || gone->child == self->destination) self->changed = true;
    }

    void close() {
        open = false;
        if (source) MIDIPortDisconnectSource(in, source);
        source = 0;
        std::lock_guard<std::mutex> lock(mutex);
        destination = 0;
    }

    void loop() {
        MIDIClientRef client = 0;
        if (MIDIClientCreate(CFSTR("opsl drumpad"), notified, this, &client) != noErr) {
            std::fprintf(stderr, "drumpad: no CoreMIDI\n");
            return;
        }
// The UMP calls that replace this one hand over packets of 32-bit words.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        const bool ready = MIDIInputPortCreate(client, CFSTR("in"), input, this, &in) == noErr &&
                           MIDIOutputPortCreate(client, CFSTR("out"), &out) == noErr;
#pragma clang diagnostic pop
        auto next = std::chrono::steady_clock::now();
        while (ready && run) {
            if (std::chrono::steady_clock::now() >= next) {
                next = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                const MIDIEndpointRef from = find(true, source), to = find(false, destination);
                if (open && (changed.exchange(false) || from != source || to != destination)) close();
                if (!open && from && to) {
                    panel.attached();
                    changed = false;
                    {
                        std::lock_guard<std::mutex> lock(mutex);
                        destination = to;
                    }
                    if (MIDIPortConnectSource(in, from, nullptr) == noErr) {
                        source = from;
                        open = true;
                    } else {
                        std::fprintf(stderr, "drumpad: cannot open the %s\n", panel.name());
                        close();
                    }
                }
            }
            if (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false) == kCFRunLoopRunFinished)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (open) {
            write(panel.dark());
            // MIDISend only queues; let it go out before the client does.
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        close();
        MIDIClientDispose(client);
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
