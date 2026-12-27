// The session on disk: the whole instrument (kit, 16 patterns, settings) as
// LxrInstrument::saveState() text, in ~/.config/lxr/session.lxr.
#pragma once

#include <memory>
#include <string>

#include "LxrInstrument.hpp"

namespace lxrapp {

// What the app always plays with, whatever a file says: its own clock, stopped, Aux
// mixed into Main (the handheld has one stereo output).
void applyAppSettings(lxr::LxrInstrument& in);

// Four on the floor, a backbeat and hats, in pattern 1 (the RNBO port's demoPattern):
// the starter set's first pattern.
void demoPattern(lxr::LxrInstrument& in);

// The sixteen starter patterns (Starter.hpp) in patterns 1-16, replacing what was there.
void starterSet(lxr::LxrInstrument& in);

// A fresh instrument: the init kit, the starter set, the app's settings.
std::unique_ptr<lxr::LxrInstrument> freshInstrument();

// Read a session into `in`. False, and `in` as it was, when there is no file or it is not
// a session this version reads.
bool loadSession(const std::string& path, lxr::LxrInstrument& in, std::string* why = nullptr);
// Write `text` to `path` through a temporary file, so a crash mid-write keeps the old one.
bool writeSession(const std::string& path, const std::string& text, std::string* why = nullptr);

// Move the file in `path`, byte for byte, to <path>.unreadable (or .unreadable-2, -3 ...:
// never over one kept before), its new name in `kept`; nothing to do when there is no
// file. False, and why, when it cannot be moved: then `path` must not be written.
bool keepAside(const std::string& path, std::string* kept = nullptr, std::string* why = nullptr);
// Before writing over a file that was not loaded: keepAside() when it is not a session
// this version reads; a session stays (true, `kept` empty).
bool keepUnreadable(const std::string& path, std::string* kept = nullptr, std::string* why = nullptr);

// The session the app starts on.
struct Opened {
	enum State { Loaded, Missing, Kept, NotKept };
	State state = Missing;
	std::string path;
	std::string why;    // when not Loaded
	std::string kept;   // Kept: the file's new name
};
// loadSession(), and keepAside() for a file that does not load.
Opened openSession(const std::string& path, lxr::LxrInstrument& in);

} // namespace lxrapp
