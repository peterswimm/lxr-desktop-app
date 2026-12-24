// Named projects: each a whole instrument (kit, 16 patterns, settings) as
// LxrInstrument::saveState() text in ~/.local/share/lxr/projects/<NAME>.lxr (honours
// $XDG_DATA_HOME). The project open is where the app saves, every 30 s and on quit,
// and is remembered in ~/.config/lxr/project for the next start.
//
// The list PROJECT's Load opens shows, in order: the untitled session
// (~/.config/lxr/session.lxr, the session before any Save as), the person's own
// projects by name, and the starter projects (Starter.hpp), which are read only:
// opening one saves a copy as "MY <NAME>", and that copy is what is open. One's own can
// be renamed, and deleted: a deleted project is moved into projectsDir()/.deleted.
//
// No SDL or sndstation types.
#pragma once

#include <string>
#include <vector>

namespace lxrapp {

struct ProjectEntry {
	enum Kind { Untitled, Own, Starter };
	Kind kind = Own;
	std::string name;   // as the list shows it
	std::string path;   // the file; empty for a starter
	int starter = -1;   // starterProjects()[starter], for a starter
};

constexpr size_t kProjectNameMax = 24;

// ~/.local/share/lxr/projects (not created here)
std::string projectsDir();
// projectsDir()/<name>.lxr
std::string projectPath(const std::string& name);
// What the list shows: the untitled session when `untitled` is a file (or is `open`),
// the person's projects by name, then the starters.
std::vector<ProjectEntry> listProjects(const std::string& untitled, const std::string& open);
// How the app names the project in `path`: "Untitled session" for `untitled`, a
// project's name, or the file's name for a file given with --session.
std::string projectName(const std::string& path, const std::string& untitled);

// A name a project may be saved under: 1-24 characters, not only spaces, no "/", not
// starting with ".". False, and why, otherwise.
bool validProjectName(const std::string& name, std::string* why = nullptr);
// `base`, or "<base> 2", "<base> 3" ..., whichever no project has yet.
std::string freeProjectName(const std::string& base);
// The trimmed name: no spaces before or after.
std::string trimName(const std::string& name);

// Rename the project in `from` to `name`, its path in `to`. False, and why, when the name
// is not one a project may have, another project has it, or the move fails.
bool renameProject(const std::string& from, const std::string& name, std::string* to, std::string* why = nullptr);
// Move the project in `path` into projectsDir()/.deleted, over an older one of its name.
bool deleteProject(const std::string& path, std::string* why = nullptr);
// projectsDir()/.deleted
std::string deletedDir();

// The project open at the last quit, "" for none; and remembering it.
std::string recallOpenProject();
bool rememberOpenProject(const std::string& path);

// The list over the screen while it is open. Up and Down move round it, A (East)
// opens the row, B (South) closes it.
class ProjectList {
public:
	enum Key { Up, Down, Do, Back };
	enum Action { None, Chose, Closed };
	static constexpr int kRows = 7;   // rows shown at once

	// Opens on the row whose path is `open`, or the first.
	void open(std::vector<ProjectEntry> entries, const std::string& openPath);
	void close() { open_ = false; }
	bool isOpen() const { return open_; }
	Action key(Key k);

	int row() const { return row_; }
	int top() const { return top_; }
	int count() const { return static_cast<int>(entries_.size()); }
	const ProjectEntry& at(int i) const { return entries_[static_cast<size_t>(i)]; }
	const ProjectEntry& chosen() const { return at(row_); }
	// The cursor on row `row` (the last, past the end), as after a delete.
	void moveTo(int row);
	const std::string& openPath() const { return openPath_; }

private:
	std::vector<ProjectEntry> entries_;
	std::string openPath_;
	int row_ = 0, top_ = 0;
	bool open_ = false;
};

} // namespace lxrapp
