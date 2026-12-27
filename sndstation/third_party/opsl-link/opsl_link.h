// An app's end of the control-surface service (../opsld): the app says what it
// is and how it stands, and does what the surfaces ask. No device code and no
// surface files; with no service running, nothing happens.
//
// A drum machine implements drumpad::DrumHost (../drumpad/drum_host.h), a synth
// launchkey::SynthHost (../drumpad/synth_host.h), as for a unit of its own; a
// synth or host that has an OPSL device definition implements ParamHost below.
// Then:
//
//     opsl::link::DrumLink surfaces(host, "b-rolla");
//     surfaces.start();
//     ... every frame: surfaces.poll();
//     surfaces.stop();            // or let it be destroyed
//
// Threads. The socket is read and written on a thread of the link's own, so no
// call here waits for it.
//   poll()     the app's thread. Every host call but the two below is made
//              inside it. It asks the host how it stands and sends what changed,
//              so it allocates: never call it from an audio thread.
//   trigger()  the link's thread, as soon as the pad's message arrives. It must
//              be safe there, must not block, and must not stop or destroy the
//              link. Queue the hit for the audio thread.
//   wake()     the link's thread: there is something for poll(). An app that
//              only runs its loop when something happens asks for a turn here.
//
// The host must outlive the link. A host's nudge, nudgeTempo and the like are
// called with a delta of 0 to ask what to show, as drumpad.h says.
//
// What to build: opsl_link.cpp, with this folder and ../drumpad on the include
// path (drum_host.h, synth_host.h, json.h); C++17, a thread library.
// opsl_link_c.h and opsl_link_c.cpp are the same for programs that are not C++.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "drum_host.h"
#include "synth_host.h"

namespace opsl::link {

struct Options {
    std::string socket;  // empty: opsl::service::socketPath()
    // A drum machine's own actions that a layout may map: DrumHost::handles is
    // asked about these.
    std::vector<std::string> actions;
};

// The connection, whichever the app's role.
class Link {
public:
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    virtual ~Link();

    void start();  // connects, and connects again whenever the service goes
    void stop();   // gives the surfaces up
    void poll();
    bool connected() const;  // the service has taken the app
    bool active() const;     // and the surfaces are this app's now

protected:
    Link(std::string app, Options options);

    // The link's thread.
    virtual void triggered(int /*voice*/) {}
    virtual void woken() {}
    // poll()'s thread. `message` is one "set", "nudge" or "action".
    virtual void received(const std::string& message) = 0;
    // Appends the lines to send. `fresh`: a new connection, so hello comes first
    // and then everything.
    virtual void report(bool fresh, std::string& out) = 0;

    const std::string m_app;
    const Options m_options;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

class DrumLink final : public Link {
public:
    // `app`: the app's id, lower case; its layouts are under layouts/<app>/.
    DrumLink(drumpad::DrumHost& host, std::string app, Options options = {});
    ~DrumLink() override;

private:
    struct State;
    void triggered(int voice) override;
    void woken() override;
    void received(const std::string& message) override;
    void report(bool fresh, std::string& out) override;

    drumpad::DrumHost& m_host;
    std::unique_ptr<State> m_state;
};

// A param's value: a number, a word or a switch.
struct Scalar {
    enum Kind { kNumber, kText, kBool };
    Kind kind = kNumber;
    double number = 0;  // a switch's too: 0 or 1
    std::string text;

    static Scalar of(double x) { return {kNumber, x, {}}; }
    static Scalar of(std::string s) { return {kText, 0, std::move(s)}; }
};

struct ParamValue {
    std::string param;  // a key of the definition's params
    Scalar value;
    std::string text;   // the app's words for it; empty: the service's
};

// A synth, or a host of one, that says what it is with an OPSL device
// definition. All but wake() are called inside poll().
struct ParamHost {
    virtual ~ParamHost() = default;
    virtual std::string title() { return {}; }
    // The device definition, as JSON. Asked at each connection, and when
    // revision() has changed. "shape_hash" may be left out: the link adds it.
    virtual std::string device() = 0;
    virtual unsigned revision() { return 0; }
    virtual void values(std::vector<ParamValue>& out) = 0;  // all of them, as they are now
    // The service worked out the new value, or could not and asks for `delta` steps.
    virtual void set(const std::string& param, const Scalar& value) = 0;
    virtual void nudge(const std::string& param, int delta) = 0;

    // Pads, 16 a page from the top left: the synth's presets, or what it likes.
    virtual int padPages() { return 0; }
    virtual launchkey::Pad pad(int /*page*/, int /*pad*/) { return {}; }
    virtual void press(int /*page*/, int /*pad*/) {}
    virtual int banks() { return 1; }
    virtual void nextBank() {}

    virtual void wake() {}
};

class ParamLink final : public Link {
public:
    ParamLink(ParamHost& host, std::string app, Options options = {});
    ~ParamLink() override;

private:
    struct State;
    void woken() override;
    void received(const std::string& message) override;
    void report(bool fresh, std::string& out) override;

    ParamHost& m_host;
    std::unique_ptr<State> m_state;
};

class SynthLink final {
public:
    SynthLink(launchkey::SynthHost& host, std::string app, Options options = {});
    ~SynthLink();

    void start() { m_link->start(); }
    void stop() { m_link->stop(); }
    void poll() { m_link->poll(); }
    bool connected() const { return m_link->connected(); }
    bool active() const { return m_link->active(); }

private:
    struct Knobs;  // the SynthHost as a ParamHost
    std::unique_ptr<Knobs> m_knobs;
    std::unique_ptr<ParamLink> m_link;  // destroyed first
};

// The device definition with its "shape_hash" (schemas/device.schema.json)
// added, if it had none. Unchanged if it is not a JSON object.
std::string withShapeHash(const std::string& device);

// A JSON string, quotes included; bytes that are not UTF-8 become '?'.
std::string quoted(const std::string& text);

// A name as a param id: lower case, [a-z0-9._-]; `fallback` if nothing is left.
std::string slug(const std::string& name, const std::string& fallback);

}  // namespace opsl::link
