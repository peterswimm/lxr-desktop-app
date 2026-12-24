#include "Session.hpp"

#include "Starter.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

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

bool loadSession(const std::string& path, lxr::LxrInstrument& in, std::string* why) {
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		if (why) *why = "no session yet";
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	if (!in.loadState(ss.str())) {
		if (why) *why = "not an LXR session";
		return false;
	}
	applyAppSettings(in);
	return true;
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
