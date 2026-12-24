// Saving, on the UI thread: the project open, every 30 s when it changed and when
// PROJECT's Save now asks; and the switches PROJECT asks for (Load, Save as, New
// session), each done once the project open is saved, so a switch never loses a change.
// A rename from the Load list waits for a save in flight, so none goes to the old name.
// The audio thread copies the state (Engine::requestSave), this thread writes it.
#pragma once

#include <cstdint>
#include <string>

#include "App.hpp"
#include "Engine.hpp"
#include "Projects.hpp"

namespace lxrapp {

class Saver {
public:
	static constexpr uint32_t kAutosaveMs = 30000;

	// `session`: the file open now; `untitled`: the untitled session's (Projects.hpp)
	Saver(Engine& engine, App& app, std::string session, std::string untitled);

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
	Switch sw_;
	uint32_t lastSave_ = 0;
	bool started_ = false;
	bool saving_ = false, forSwitch_ = false;
	std::string saveTo_;   // where the save in flight goes
};

} // namespace lxrapp
