// Saving, on the UI thread: the project open, every 30 s when it changed and when
// PROJECT's Save now asks; and the switches PROJECT asks for (Load, Save as, New
// session), each done once the project open is saved, so a switch never loses a change.
// A rename from the Load list waits for a save in flight, so none goes to the old name.
// The audio thread copies the state (Engine::requestSave), this thread writes it.
// A file that does not load is never written over: it is moved aside first (Session.hpp),
// and left alone when it cannot be.
#pragma once

#include <cstdint>
#include <string>

#include "App.hpp"
#include "Engine.hpp"
#include "Projects.hpp"
#include "Session.hpp"

namespace lxrapp {

class Saver {
public:
	static constexpr uint32_t kAutosaveMs = 30000;

	// `session`: the file open now; `untitled`: the untitled session's (Projects.hpp)
	Saver(Engine& engine, App& app, std::string session, std::string untitled);

	// How the session the app started on opened: told to the player on the next frame().
	void started(const Opened& opened);
	// Write `text` to `path`, keeping aside first a file there that was not loaded.
	bool write(const std::string& path, const std::string& text, std::string* why = nullptr);
	// Once a frame, after App::frame().
	void frame(uint32_t nowMs);
	// The file the project open is saved in.
	const std::string& session() const { return session_; }

private:
	struct Switch {
		enum Kind { None, Open, SaveAs, New, Rename } kind = None;
		ProjectEntry entry;   // Open, Rename
		std::string path;     // SaveAs: the file; Rename: the new name
	};
	void take();
	void doSwitch();
	void doRename();
	void fail(const std::string& what, const std::string& why);

	Engine& engine_;
	App& app_;
	std::string session_, untitled_;
	std::string unkept_;   // a file that did not load and could not be moved aside
	std::string notice_;   // for the next frame's toast
	Switch sw_;
	uint32_t lastSave_ = 0;
	bool started_ = false;
	bool saving_ = false, forSwitch_ = false;
	std::string saveTo_;   // where the save in flight goes
};

} // namespace lxrapp
