#include "Saver.hpp"

#include <cstdio>
#include <memory>

#include "Session.hpp"
#include "Starter.hpp"

namespace lxrapp {

Saver::Saver(Engine& engine, App& app, std::string session, std::string untitled)
    : engine_(engine), app_(app), session_(std::move(session)), untitled_(std::move(untitled)) {}

void Saver::fail(const std::string& what, const std::string& why) {
	app_.toast(what);
	std::fprintf(stderr, "lxr: %s: %s\n", what.c_str(), why.c_str());
}

void Saver::started(const Opened& opened) {
	if (opened.state == Opened::Kept) {
		std::fprintf(stderr, "lxr: %s: %s: kept as %s\n", opened.path.c_str(), opened.why.c_str(), opened.kept.c_str());
		notice_ = "Unreadable session kept aside";
	} else if (opened.state == Opened::NotKept) {
		unkept_ = opened.path;
		std::fprintf(stderr, "lxr: %s: %s: it will not be written over\n", opened.path.c_str(), opened.why.c_str());
		notice_ = "Unreadable session: not saving over it";
	}
}

bool Saver::write(const std::string& path, const std::string& text, std::string* why) {
	std::string kept;
	if (path == unkept_) {
		// the instrument in memory is not this file, whatever it reads as now
		if (!keepAside(path, &kept, why)) return false;
		unkept_.clear();
	} else if (path != session_ && !keepUnreadable(path, &kept, why)) {
		return false;
	}
	if (!kept.empty()) {
		std::fprintf(stderr, "lxr: %s: unreadable: kept as %s\n", path.c_str(), kept.c_str());
		notice_ = "Unreadable file kept aside";
	}
	return writeSession(path, text, why);
}

// PROJECT's next request, when no switch is waiting
void Saver::take() {
	if (sw_.kind != Switch::None) return;
	App::ProjectRequest q = app_.takeProjectRequest();
	if (q.kind == App::ProjectRequest::Open) sw_ = {Switch::Open, q.entry, ""};
	else if (q.kind == App::ProjectRequest::SaveAs) sw_ = {Switch::SaveAs, {}, projectPath(q.name)};
	else if (q.kind == App::ProjectRequest::Rename) sw_ = {Switch::Rename, q.entry, q.name};
	else if (app_.takeResetRequest()) sw_ = {Switch::New, {}, ""};
}

// Open or New: the next instrument, and the file it is saved in from now on
void Saver::doSwitch() {
	const Switch sw = sw_;
	sw_ = {};
	std::unique_ptr<lxr::LxrInstrument> next;
	std::string path, why;
	bool writeFirst = false;
	if (sw.kind == Switch::New) {
		next = freshInstrument();
		path = untitled_;
		writeFirst = true;
	} else if (sw.entry.kind == ProjectEntry::Starter) {
		// read only: opened as a copy of the person's own, MY <NAME>
		next = starterInstrument(starterProjects()[static_cast<size_t>(sw.entry.starter)]);
		path = projectPath(freeProjectName("MY " + sw.entry.name));
		writeFirst = true;
	} else {
		next = std::make_unique<lxr::LxrInstrument>();
		if (!loadSession(sw.entry.path, *next, &why)) return fail("Could not open " + sw.entry.name, why);
		path = sw.entry.path;
	}
	if (writeFirst && !write(path, next->saveState(), &why))
		return fail("Could not save " + projectName(path, untitled_), why);
	engine_.replace(std::move(next));
	session_ = path;
	if (!rememberOpenProject(session_)) std::fprintf(stderr, "lxr: could not remember the project open\n");
	app_.opened(session_);
	const std::string name = projectName(session_, untitled_);
	if (sw.kind == Switch::New) app_.toast("New session: the starter set");
	else if (sw.entry.kind == ProjectEntry::Starter) app_.toast("Opened your copy of " + sw.entry.name + ": " + name);
	else app_.toast("Opened " + name);
}

// A project of one's own to a new name; the open one too, which is saved under it from now on
void Saver::doRename() {
	const Switch sw = sw_;
	sw_ = {};
	std::string to, why;
	if (!renameProject(sw.entry.path, sw.path, &to, &why)) return fail("Could not rename " + sw.entry.name, why);
	if (sw.entry.path == unkept_) unkept_ = to;
	if (sw.entry.path == session_) {
		session_ = to;
		if (!rememberOpenProject(session_)) std::fprintf(stderr, "lxr: could not remember the project open\n");
		app_.renamed(session_);
	}
	app_.toast("Renamed " + projectName(to, untitled_));
}

void Saver::frame(uint32_t now) {
	if (!started_) {
		started_ = true;
		lastSave_ = now;
	}
	if (!notice_.empty()) {
		app_.toast(notice_);
		notice_.clear();
	}
	take();
	if (!saving_) {
		bool save = app_.takeSaveRequest() || (app_.unsaved() && now - lastSave_ >= kAutosaveMs);
		saveTo_ = session_;
		forSwitch_ = false;
		if (sw_.kind == Switch::Rename) {
			doRename();
		} else if (sw_.kind == Switch::SaveAs) {
			save = forSwitch_ = true;
			saveTo_ = sw_.path;
		} else if (sw_.kind != Switch::None && app_.unsaved()) {
			save = forSwitch_ = true;
		} else if (sw_.kind != Switch::None) {
			doSwitch();
			lastSave_ = now;
		}
		if (save) saving_ = engine_.requestSave();
	}
	std::string text;
	if (!saving_ || !engine_.takeSave(text)) return;
	saving_ = false;
	lastSave_ = now;
	std::string err;
	const bool ok = write(saveTo_, text, &err);
	if (!ok) std::fprintf(stderr, "lxr: could not save %s: %s\n", saveTo_.c_str(), err.c_str());
	if (!forSwitch_) {
		app_.saved(ok);
	} else if (!ok) {
		if (saveTo_ == session_) app_.saved(false);   // a failed Save as leaves the open one as it was
		app_.toast("Could not save " + projectName(saveTo_, untitled_) + ": " + err);
		sw_ = {};
	} else if (sw_.kind == Switch::SaveAs) {
		sw_ = {};
		session_ = saveTo_;
		if (!rememberOpenProject(session_)) std::fprintf(stderr, "lxr: could not remember the project open\n");
		app_.opened(session_);
		app_.toast("Saved as " + projectName(session_, untitled_));
	} else {
		doSwitch();
	}
}

} // namespace lxrapp
