// drumpad_c.h over drumpad.h.
// SPDX-License-Identifier: Unlicense
#include "drumpad_c.h"

#include "drumpad.h"
#include "launchkey.h"

namespace {

struct CHost : opsl::drumpad::DrumHost {
    opsl_drumpad_host c;
    explicit CHost(const opsl_drumpad_host& host) : c(host) {}

    static constexpr size_t kText = 64;
    std::string title() override {
        char out[kText] = {};
        c.title(c.user, out, sizeof out);
        return out;
    }
    int voices() override { return c.voices(c.user); }
    std::string voiceName(int v) override {
        char out[kText] = {};
        c.voice_name(c.user, v, out, sizeof out);
        return out;
    }
    void trigger(int v) override { c.trigger(c.user, v); }
    void wake() override { c.wake(c.user); }
    int steps(int v) override { return c.steps(c.user, v); }
    bool step(int v, int s) override { return c.step(c.user, v, s) != 0; }
    void setStep(int v, int s, bool on) override { c.set_step(c.user, v, s, on); }
    int playhead(int v) override { return c.playhead(c.user, v); }
    bool playing() override { return c.playing(c.user) != 0; }
    void setPlaying(bool on) override { c.set_playing(c.user, on); }
    void restart() override { c.restart(c.user); }
    bool muted(int v) override { return c.muted(c.user, v) != 0; }
    void setMuted(int v, bool on) override { c.set_muted(c.user, v, on); }
    int banks() override { return c.banks(c.user); }
    int bank() override { return c.bank(c.user); }
    void setBank(int b) override { c.set_bank(c.user, b); }
    int params(int v) override { return c.params(c.user, v); }
    opsl::drumpad::Param param(int v, int p) override {
        char name[kText] = {}, value[kText] = {};
        c.param(c.user, v, p, name, sizeof name, value, sizeof value);
        return {name, value};
    }
    void nudge(int v, int p, int d) override { c.nudge(c.user, v, p, d); }

    unsigned features() override { return c.features ? c.features(c.user) : 0; }
    void clearVoice(int v) override { c.clear_voice(c.user, v); }
    void clearPattern() override { c.clear_pattern(c.user); }
    void copyVoice(int from, int to) override { c.copy_voice(c.user, from, to); }
    int patterns() override { return c.patterns(c.user); }
    int pattern() override { return c.pattern(c.user); }
    void setPattern(int p) override { c.set_pattern(c.user, p); }
    void setLength(int v, int n) override { c.set_length(c.user, v, n); }
    std::string nudgeSwing(int d) override {
        char out[kText] = {};
        c.nudge_swing(c.user, d, out, sizeof out);
        return out;
    }
    std::string nudgeTempo(int d) override {
        char out[kText] = {};
        c.nudge_tempo(c.user, d, out, sizeof out);
        return out;
    }
    std::string nudgeLevel(int v, int d) override {
        char out[kText] = {};
        c.nudge_level(c.user, v, d, out, sizeof out);
        return out;
    }
    int favourite(int v, int slot) override { return c.favourite(c.user, v, slot); }
    void nextView() override { c.next_view(c.user); }
    int kits() override { return c.kits(c.user); }
    void loadKit(int k) override { c.load_kit(c.user, k); }
    void toggleSolo(int v) override { c.toggle_solo(c.user, v); }
    bool soloed(int v) override { return c.soloed(c.user, v) != 0; }
    bool handles(const std::string& a) override { return c.handles && c.handles(c.user, a.c_str()) != 0; }
    std::string act(const std::string& a, int value) override {
        char out[kText] = {};
        c.act(c.user, a.c_str(), value, out, sizeof out);
        return out;
    }
};

}  // namespace

struct opsl_drumpad {
    CHost host;
    opsl::drumpad::Device device{host};
    explicit opsl_drumpad(const opsl_drumpad_host& c) : host(c) {}
};

extern "C" {

opsl_drumpad* opsl_drumpad_new(const opsl_drumpad_host* host) { return new opsl_drumpad(*host); }
void opsl_drumpad_free(opsl_drumpad* pad) { delete pad; }
void opsl_drumpad_start(opsl_drumpad* pad) { pad->device.start(); }
int opsl_drumpad_connected(const opsl_drumpad* pad) { return pad->device.connected(); }
void opsl_drumpad_poll(opsl_drumpad* pad) { pad->device.poll(); }
int opsl_drumpad_set_layout(opsl_drumpad* pad, const char* json, char* error, size_t size) {
    std::string why;
    const bool ok = pad->device.controller().setLayout(json, &why);
    if (error && size) error[why.copy(error, size - 1)] = 0;
    return ok;
}
void opsl_drumpad_simulate(opsl_drumpad* pad, const uint8_t* report, size_t size) {
    pad->device.controller().feed(report, size);
    pad->device.controller().poll();
}
int opsl_drumpad_set_launchkey_layout(opsl_drumpad* pad, const char* json, char* error, size_t size) {
    std::string why;
    const bool ok = pad->device.launchkey().setLayout(json, &why);
    if (error && size) error[why.copy(error, size - 1)] = 0;
    return ok;
}
void opsl_drumpad_simulate_launchkey(opsl_drumpad* pad, const uint8_t* midi, size_t size) {
    pad->device.launchkey().feed(midi, size);
    pad->device.launchkey().poll();
}

}  // extern "C"
