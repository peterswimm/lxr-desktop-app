#include "Session.hpp"

#include "Starter.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include <unistd.h>

namespace lxrapp {

void applyAppSettings(lxr::LxrInstrument& in) {
	in.setParam(lxr::kIdSeqMode, 1);
	in.setParam(lxr::kIdPlay, 0);
	in.setParam(lxr::kIdOutputs, 0);
	in.dropChanges();
}

void demoPattern(lxr::LxrInstrument& in) { writeStarterPattern(in, 0, 0); }

void starterSet(lxr::LxrInstrument& in) {
	for (int i = 0; i < kStarterPatterns; i++) writeStarterPattern(in, i, i);
}

std::unique_ptr<lxr::LxrInstrument> starterInstrument(const StarterProject& p) {
	auto in = std::make_unique<lxr::LxrInstrument>();
	for (int k = 0; k < p.count; k++) writeStarterPattern(*in, p.first + k, k);
	in->setParam(lxr::kIdBpm, p.bpm);
	applyAppSettings(*in);
	return in;
}

std::unique_ptr<lxr::LxrInstrument> freshInstrument() { return starterInstrument(starterProjects()[0]); }

namespace {

// all of the file, or false: never a part of it
bool readFile(const std::string& path, std::string* text, std::string* why) {
	FILE* f = std::fopen(path.c_str(), "rb");
	if (!f) {
		if (why) *why = std::strerror(errno);
		return false;
	}
	char buf[4096];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text->append(buf, n);
	const bool ok = !std::ferror(f);
	if (!ok && why) *why = std::strerror(errno);
	std::fclose(f);
	return ok;
}

bool noFile(const std::string& path) {
	std::error_code ec;
	return std::filesystem::status(path, ec).type() == std::filesystem::file_type::not_found;
}

} // namespace

bool loadSession(const std::string& path, lxr::LxrInstrument& in, std::string* why) {
	if (noFile(path)) {
		if (why) *why = "no session yet";
		return false;
	}
	std::string text;
	if (!readFile(path, &text, why)) return false;
	if (!in.loadState(text)) {
		if (why) *why = "not an LXR session this version reads";
		return false;
	}
	applyAppSettings(in);
	return true;
}

bool keepAside(const std::string& path, std::string* kept, std::string* why) {
	namespace fs = std::filesystem;
	if (kept) kept->clear();
	if (noFile(path)) return true;
	std::error_code ec;
	if (!fs::is_regular_file(path, ec)) {
		if (why) *why = ec ? ec.message() : "not a file";
		return false;
	}
	std::string to = path + ".unreadable";
	for (int k = 2;; k++) {
		const fs::file_type there = fs::symlink_status(to, ec).type();
		if (there == fs::file_type::not_found) break;
		if (there == fs::file_type::none) {
			if (why) *why = ec.message();
			return false;
		}
		to = path + ".unreadable-" + std::to_string(k);
	}
	// a move, not a copy: the same bytes, even of a file that cannot be read
	fs::rename(path, to, ec);
	if (ec) {
		if (why) *why = ec.message();
		return false;
	}
	if (kept) *kept = to;
	return true;
}

bool keepUnreadable(const std::string& path, std::string* kept, std::string* why) {
	if (kept) kept->clear();
	lxr::LxrInstrument probe;
	return loadSession(path, probe) || keepAside(path, kept, why);
}

Opened openSession(const std::string& path, lxr::LxrInstrument& in) {
	Opened o;
	o.path = path;
	if (loadSession(path, in, &o.why)) {
		o.state = Opened::Loaded;
		return o;
	}
	if (noFile(path)) return o;
	std::string why;
	if (keepAside(path, &o.kept, &why)) {
		o.state = Opened::Kept;
	} else {
		o.state = Opened::NotKept;
		o.why += "; could not keep it: " + why;
	}
	return o;
}

bool writeSession(const std::string& path, const std::string& text, std::string* why) {
	namespace fs = std::filesystem;
	std::error_code ec;
	const fs::path p(path);
	if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
	const std::string tmp = path + ".tmp";
	FILE* f = std::fopen(tmp.c_str(), "wb");
	if (!f) {
		if (why) *why = std::strerror(errno);
		return false;
	}
	const bool wrote = std::fwrite(text.data(), 1, text.size(), f) == text.size();
	// to the card itself before the rename: a handheld can lose power at any moment
	const bool flushed = std::fflush(f) == 0 && fsync(fileno(f)) == 0;
	const bool closed = std::fclose(f) == 0;
	if (!wrote || !flushed || !closed) {
		if (why) *why = "short write";
		std::remove(tmp.c_str());
		return false;
	}
	fs::rename(tmp, p, ec);
	if (ec) {
		if (why) *why = ec.message();
		std::remove(tmp.c_str());
		return false;
	}
	return true;
}

} // namespace lxrapp
