#include "Projects.hpp"

#include <sndstation/appcfg.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "Session.hpp"
#include "Starter.hpp"

namespace lxrapp {

namespace fs = std::filesystem;

namespace {

constexpr const char* kExt = ".lxr";

std::string lower(std::string s) {
	for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

bool isFile(const std::string& p) {
	std::error_code ec;
	return !p.empty() && fs::is_regular_file(p, ec);
}

} // namespace

std::string projectsDir() {
	const char* data = std::getenv("XDG_DATA_HOME");
	std::string base;
	if (data && *data) base = data;
	else if (const char* home = std::getenv("HOME"); home && *home) base = std::string(home) + "/.local/share";
	else base = ".";
	return base + "/lxr/projects";
}

std::string projectPath(const std::string& name) { return projectsDir() + "/" + name + kExt; }

std::string projectName(const std::string& path, const std::string& untitled) {
	if (path == untitled) return "Untitled session";
	return fs::path(path).stem().string();
}

std::vector<ProjectEntry> listProjects(const std::string& untitled, const std::string& open) {
	std::vector<ProjectEntry> out;
	if (isFile(untitled) || open == untitled) out.push_back({ProjectEntry::Untitled, "Untitled session", untitled, -1});

	std::vector<ProjectEntry> own;
	std::error_code ec;
	for (fs::directory_iterator it(projectsDir(), ec), end; !ec && it != end; it.increment(ec)) {
		const fs::path& p = it->path();
		if (p.extension() != kExt || !it->is_regular_file(ec)) continue;
		const std::string name = p.stem().string();
		if (name.empty() || name[0] == '.') continue;
		own.push_back({ProjectEntry::Own, name, p.string(), -1});
	}
	// a project open from a file the folder does not have (yet) is still shown
	if (!open.empty() && open != untitled && open.rfind(projectsDir() + "/", 0) == 0 &&
	    std::none_of(own.begin(), own.end(), [&](const ProjectEntry& e) { return e.path == open; }))
		own.push_back({ProjectEntry::Own, fs::path(open).stem().string(), open, -1});
	std::sort(own.begin(), own.end(), [](const ProjectEntry& a, const ProjectEntry& b) {
		const std::string la = lower(a.name), lb = lower(b.name);
		return la != lb ? la < lb : a.name < b.name;
	});
	out.insert(out.end(), own.begin(), own.end());

	const auto& starters = starterProjects();
	for (size_t i = 0; i < starters.size(); i++)
		out.push_back({ProjectEntry::Starter, starters[i].name, "", static_cast<int>(i)});
	return out;
}

std::string trimName(const std::string& name) {
	const size_t a = name.find_first_not_of(' ');
	if (a == std::string::npos) return "";
	return name.substr(a, name.find_last_not_of(' ') - a + 1);
}

bool validProjectName(const std::string& name, std::string* why) {
	const std::string n = trimName(name);
	const char* bad = nullptr;
	if (n.empty()) bad = "Type a name";
	else if (n.size() > kProjectNameMax) bad = "At most 24 characters";
	else if (n.find('/') != std::string::npos) bad = "A name has no /";
	else if (n[0] == '.') bad = "A name does not start with .";
	if (bad && why) *why = bad;
	return !bad;
}

std::string freeProjectName(const std::string& base) {
	if (!isFile(projectPath(base))) return base;
	for (int k = 2;; k++) {
		const std::string n = base + " " + std::to_string(k);
		if (!isFile(projectPath(n))) return n;
	}
}

bool renameProject(const std::string& from, const std::string& name, std::string* to, std::string* why) {
	if (!validProjectName(name, why)) return false;
	const std::string dest = projectPath(trimName(name));
	if (to) *to = dest;
	if (dest == from) return true;
	// a name another project has (a name differing only in case is the same file on macOS)
	std::error_code ec;
	if (fs::exists(dest, ec) && !fs::equivalent(dest, from, ec)) {
		if (why) *why = "There is a project " + trimName(name);
		return false;
	}
	fs::rename(from, dest, ec);
	if (ec && why) *why = ec.message();
	return !ec;
}

std::string deletedDir() { return projectsDir() + "/.deleted"; }

bool deleteProject(const std::string& path, std::string* why) {
	std::error_code ec;
	fs::create_directories(deletedDir(), ec);
	if (!ec) fs::rename(path, deletedDir() + "/" + fs::path(path).filename().string(), ec);
	if (ec && why) *why = ec.message();
	return !ec;
}

std::string recallOpenProject() {
	std::ifstream f(sndstation::appcfg::userPath("project"));
	std::string line;
	if (!f || !std::getline(f, line)) return "";
	return line;
}

bool rememberOpenProject(const std::string& path) {
	return writeSession(sndstation::appcfg::userPath("project"), path + "\n");
}

// ---------------------------------------------------------------- the list
void ProjectList::open(std::vector<ProjectEntry> entries, const std::string& openPath) {
	entries_ = std::move(entries);
	openPath_ = openPath;
	row_ = 0;
	for (int i = 0; i < count(); i++)
		if (!at(i).path.empty() && at(i).path == openPath) row_ = i;
	top_ = std::clamp(row_ - kRows / 2, 0, std::max(0, count() - kRows));
	open_ = count() > 0;
}

void ProjectList::moveTo(int row) {
	if (!count()) return;
	row_ = std::clamp(row, 0, count() - 1);
	if (row_ < top_) top_ = row_;
	if (row_ >= top_ + kRows) top_ = row_ - kRows + 1;
}

ProjectList::Action ProjectList::key(Key k) {
	if (!open_) return None;
	const int n = count();
	switch (k) {
	case Up: row_ = (row_ + n - 1) % n; break;
	case Down: row_ = (row_ + 1) % n; break;
	case Back: open_ = false; return Closed;
	case Do: open_ = false; return Chose;
	}
	if (row_ < top_) top_ = row_;
	if (row_ >= top_ + kRows) top_ = row_ - kRows + 1;
	return None;
}

} // namespace lxrapp
