// Projects and the starter set: every starter pattern holds steps and every starter
// project survives a save and a load; the project list's order, names, renaming,
// deleting and the project remembered; and PROJECT's Save as, Load (a project of one's
// own and a starter, which opens as a copy), the list's rename and delete, and New
// session, through the app and the Saver, with the audio thread stood in for by
// render(); and files that do not load, which are kept. HOME and the XDG folders are the test's own.
#include <sndstation/appcfg.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "App.hpp"
#include "Engine.hpp"
#include "Projects.hpp"
#include "Saver.hpp"
#include "Session.hpp"
#include "Starter.hpp"

using namespace lxrapp;
namespace fs = std::filesystem;
namespace pad = sndstation::pad;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
	do {                                                                         \
		if (!(cond)) {                                                           \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
			failures++;                                                          \
		}                                                                        \
	} while (0)

int stepsIn(lxr::LxrInstrument& in, int pattern) {
	int n = 0;
	for (int t = 0; t < 7; t++)
		for (int s = 0; s < 64; s++) n += in.seq().isMainStepActive(t, s, pattern) != 0;
	return n;
}

bool isFile(const std::string& p) {
	std::error_code ec;
	return fs::is_regular_file(p, ec);
}

double bpmIn(const std::string& path) {
	lxr::LxrInstrument in;
	return loadSession(path, in) ? in.value(lxr::kIdBpm) : -1;
}

void testStarter() {
	// every pattern of the set holds steps, in the slot of its number
	auto fresh = freshInstrument();
	for (int p = 0; p < kStarterPatterns; p++) CHECK(stepsIn(*fresh, p) > 0);
	CHECK(starterPatternName(0) == "House 1" && starterPatternName(15) == "Electro 4");
	// pattern 1 is still the demo beat
	lxr::LxrInstrument demo, first;
	demoPattern(demo);
	writeStarterPattern(first, 0, 0);
	CHECK(demo.saveState() == first.saveState());
	CHECK(demo.seq().isMainStepActive(6, 14, 0) && !demo.seq().isMainStepActive(5, 14, 0));
	// a short row is a short track: Techno 3's Drum 3 in threes
	lxr::LxrInstrument poly;
	writeStarterPattern(poly, 6, 2);
	CHECK(poly.seq().trackLen(2, 2) == 3 && poly.seq().trackLen(2, 0) == 16);
	// a pattern's own shuffle: Electro 3
	lxr::LxrInstrument swung;
	writeStarterPattern(swung, 14, 0);
	CHECK(swung.seq().patShuffle(0) == 40);

	// each starter project: its tempo, its patterns from slot 1 and nothing after, and
	// a save and a load give the same project
	const auto& projects = starterProjects();
	CHECK(projects.size() == 5 && projects[0].name == "STARTER SET" && projects[0].count == 16);
	for (const StarterProject& sp : projects) {
		auto in = starterInstrument(sp);
		CHECK(in->value(lxr::kIdBpm) == sp.bpm);
		for (int p = 0; p < 16; p++) CHECK((stepsIn(*in, p) > 0) == (p < sp.count));
		const std::string text = in->saveState();
		lxr::LxrInstrument back;
		CHECK(back.loadState(text));
		CHECK(back.saveState() == text);
	}
}

void testFiles(const std::string& root) {
	const std::string untitled = sndstation::appcfg::userPath("session.lxr");
	CHECK(projectsDir() == root + "/data/lxr/projects");
	CHECK(projectPath("MY BEAT") == root + "/data/lxr/projects/MY BEAT.lxr");

	// nothing saved yet: the starters alone, in order
	std::vector<ProjectEntry> l = listProjects(untitled, untitled);
	CHECK(l.size() == 6 && l[0].kind == ProjectEntry::Untitled && l[1].name == "STARTER SET" &&
	      l[5].name == "ELECTRO" && l[5].kind == ProjectEntry::Starter && l[5].path.empty());
	l = listProjects(untitled, "");
	CHECK(l.size() == 5 && l[0].kind == ProjectEntry::Starter);

	// the person's own, by name whatever the case, between the untitled session and the starters
	CHECK(writeSession(projectPath("beta"), freshInstrument()->saveState()));
	CHECK(writeSession(projectPath("ALPHA"), freshInstrument()->saveState()));
	CHECK(writeSession(projectPath("Gamma"), "not a project"));
	CHECK(writeSession(untitled, freshInstrument()->saveState()));
	l = listProjects(untitled, untitled);
	CHECK(l.size() == 9 && l[0].kind == ProjectEntry::Untitled && l[1].name == "ALPHA" && l[2].name == "beta" &&
	      l[3].name == "Gamma" && l[3].kind == ProjectEntry::Own && l[4].kind == ProjectEntry::Starter);
	CHECK(projectName(projectPath("beta"), untitled) == "beta");
	CHECK(projectName(untitled, untitled) == "Untitled session");

	// names
	CHECK(validProjectName("MY BEAT") && validProjectName("  A1-2+3  ") && trimName("  A B ") == "A B");
	CHECK(!validProjectName("") && !validProjectName("   ") && !validProjectName("A/B") && !validProjectName(".X"));
	CHECK(!validProjectName(std::string(25, 'A')) && validProjectName(std::string(24, 'A')));
	CHECK(freeProjectName("HOUSE") == "HOUSE");
	CHECK(writeSession(projectPath("HOUSE"), "x") && writeSession(projectPath("HOUSE 2"), "x"));
	CHECK(freeProjectName("HOUSE") == "HOUSE 3");

	// renaming: to a free name, to its own name, not over another, not to a bad name
	std::string to, why;
	CHECK(renameProject(projectPath("beta"), " DELTA ", &to) && to == projectPath("DELTA"));
	CHECK(isFile(projectPath("DELTA")) && !isFile(projectPath("beta")));
	CHECK(renameProject(projectPath("DELTA"), "DELTA", &to) && isFile(projectPath("DELTA")));
	CHECK(!renameProject(projectPath("DELTA"), "ALPHA", &to, &why) && why == "There is a project ALPHA");
	CHECK(isFile(projectPath("DELTA")) && isFile(projectPath("ALPHA")));
	CHECK(!renameProject(projectPath("DELTA"), "A/B", &to) && isFile(projectPath("DELTA")));
	CHECK(renameProject(projectPath("DELTA"), "beta", &to));
	// deleting: into .deleted, out of the list, over an older one of the name
	CHECK(deleteProject(projectPath("ALPHA")));
	CHECK(!isFile(projectPath("ALPHA")) && isFile(deletedDir() + "/ALPHA.lxr"));
	CHECK(writeSession(projectPath("ALPHA"), "again") && deleteProject(projectPath("ALPHA")));
	CHECK(isFile(deletedDir() + "/ALPHA.lxr"));
	l = listProjects(untitled, untitled);
	CHECK(l.size() == 10 && l[1].name == "beta" && l[2].name == "Gamma" && l[3].name == "HOUSE");

	// the project remembered
	CHECK(rememberOpenProject(projectPath("beta")));
	CHECK(recallOpenProject() == projectPath("beta"));

	std::error_code ec;
	fs::remove_all(projectsDir(), ec);
	fs::remove(untitled, ec);
}

// The app, the engine and the Saver, as main runs them, with render() for the audio thread.
struct Rig {
	Engine engine;
	App app{engine};
	std::string untitled = sndstation::appcfg::userPath("session.lxr");
	Saver saver{engine, app, untitled, untitled};
	pad::State st;
	uint32_t now = 1000;

	Rig() {
		starterSet(engine.instrument());
		applyAppSettings(engine.instrument());
		engine.setSampleRate(48000);
		app.info().file = untitled;
		app.info().untitled = untitled;
		run();
	}
	// the audio thread's part, a frame, and the Saver's, a few times over
	void run(int frames = 6) {
		std::vector<float> buf(2 * 512);
		for (int i = 0; i < frames; i++) {
			engine.render(buf.data(), 512);
			now += 16;
			app.frame(now);
			saver.frame(now);
		}
	}
	void tap(pad::Button b) {
		st.bits |= pad::bit(b);
		app.event({b, true}, st);
		st.bits &= ~pad::bit(b);
		app.event({b, false}, st);
	}
	double bpm() { return engine.reader().value(lxr::kIdBpm); }
	// Tempo, PROJECT's first row: A + Up, ten more
	void tempoUp() {
		app.setScreen(Screen::Project);
		st.bits |= pad::bit(pad::East);
		app.event({pad::East, true}, st);
		tap(pad::Up);
		st.bits &= ~pad::bit(pad::East);
		app.event({pad::East, false}, st);
		run();
	}
	// the open list's cursor down to `name` (of that kind)
	bool find(const std::string& name, ProjectEntry::Kind kind = ProjectEntry::Own) {
		auto here = [&] { return app.projectList().chosen().name == name && app.projectList().chosen().kind == kind; };
		for (int i = 0; i < 32 && !here(); i++) tap(pad::Down);
		return here();
	}
	// PROJECT's Load, down the list to `name` (of that kind), A
	bool load(const std::string& name, ProjectEntry::Kind kind = ProjectEntry::Own) {
		app.openProjectList();
		if (!find(name, kind)) return false;
		tap(pad::East);
		run();
		return !app.projectListOpen();
	}
	// the Load list's X on `from`, `to` typed, START; true when the keys closed
	bool renameFromList(const std::string& from, const std::string& to) {
		app.openProjectList();
		if (!find(from)) return false;
		tap(pad::North);
		if (!app.renaming()) return false;
		app.nameKeyboard().setText(to);
		tap(pad::Start);
		run();
		return !app.renaming();
	}
	void saveAs(const std::string& name) {
		app.openSaveAs();
		app.nameKeyboard().setText(name);
		tap(pad::Start);
		run();
	}
};

void testSwitching() {
	Rig r;
	CHECK(r.bpm() == 120 && r.engine.current().used == 0xffff);

	// Save as: the project is saved under its name, is open, and is remembered
	r.tempoUp();
	CHECK(r.app.unsaved());
	r.saveAs("MY BEAT");
	const std::string mine = projectPath("MY BEAT");
	CHECK(!r.app.savingAs());
	CHECK(isFile(mine) && bpmIn(mine) == 130);
	CHECK(r.saver.session() == mine && r.app.info().file == mine && recallOpenProject() == mine);
	CHECK(!r.app.unsaved());

	// a name a project may not have: the keys stay open, nothing is saved
	r.saveAs("A/B");
	CHECK(r.app.savingAs() && r.saver.session() == mine);
	r.tap(pad::Menu);
	CHECK(!r.app.savingAs());

	// Load a starter, with a change not yet saved: the change goes into MY BEAT first,
	// then the starter opens as a copy, MY TECHNO, at its tempo
	r.tempoUp();
	CHECK(r.app.unsaved() && bpmIn(mine) == 130);
	CHECK(r.load("TECHNO", ProjectEntry::Starter));
	CHECK(bpmIn(mine) == 140);
	const std::string techno = projectPath("MY TECHNO");
	CHECK(r.saver.session() == techno && isFile(techno));
	CHECK(r.bpm() == 132 && r.engine.current().used == 0x000f && recallOpenProject() == techno);
	// the starter again: a second copy
	CHECK(r.load("TECHNO", ProjectEntry::Starter));
	CHECK(r.saver.session() == projectPath("MY TECHNO 2") && isFile(techno));

	// X renames from the list: the open project, which is saved under the new name from now on
	CHECK(r.renameFromList("MY TECHNO 2", "PEAK TIME"));
	CHECK(r.saver.session() == projectPath("PEAK TIME") && r.app.info().file == projectPath("PEAK TIME"));
	CHECK(isFile(projectPath("PEAK TIME")) && !isFile(projectPath("MY TECHNO 2")));
	CHECK(recallOpenProject() == projectPath("PEAK TIME"));
	r.tempoUp();
	r.now += Saver::kAutosaveMs;   // the autosave goes to the new name
	r.run();
	CHECK(bpmIn(projectPath("PEAK TIME")) == 142 && !isFile(projectPath("MY TECHNO 2")));
	// ... one not open; and not over another, where the keys stay open
	CHECK(r.renameFromList("MY TECHNO", "WARMUP"));
	CHECK(isFile(projectPath("WARMUP")) && !isFile(techno) && r.saver.session() == projectPath("PEAK TIME"));
	CHECK(!r.renameFromList("WARMUP", "MY BEAT") && r.app.renaming());
	r.tap(pad::Menu);
	CHECK(!r.app.renaming() && isFile(projectPath("WARMUP")));
	// ... and not a starter
	r.app.openProjectList();
	CHECK(r.find("HOUSE", ProjectEntry::Starter));
	r.tap(pad::North);
	CHECK(r.app.projectListOpen() && !r.app.renaming());

	// Y twice deletes one not open, into .deleted; not the open one, not a starter
	CHECK(r.find("WARMUP"));
	r.tap(pad::West);
	CHECK(isFile(projectPath("WARMUP")));
	r.tap(pad::West);
	CHECK(!isFile(projectPath("WARMUP")) && isFile(deletedDir() + "/WARMUP.lxr") && r.app.projectListOpen());
	CHECK(r.find("PEAK TIME"));
	r.tap(pad::West);
	r.tap(pad::West);
	CHECK(isFile(projectPath("PEAK TIME")));
	CHECK(r.find("HOUSE", ProjectEntry::Starter));
	r.tap(pad::West);
	r.tap(pad::West);
	r.tap(pad::South);
	CHECK(!r.app.projectListOpen());

	// Load one's own: MY BEAT, as it was saved
	CHECK(r.load("MY BEAT"));
	CHECK(r.saver.session() == mine && r.bpm() == 140 && r.engine.current().used == 0xffff);
	// the open project, chosen again: nothing to do
	CHECK(r.load("MY BEAT"));
	CHECK(r.saver.session() == mine);

	// New session (A twice): the untitled session, the starter set, at 120
	r.app.setScreen(Screen::Project);
	for (int i = 0; i < 9; i++) r.tap(pad::Down);   // Tempo .. New session
	r.tap(pad::East);
	r.tap(pad::East);
	r.run();
	CHECK(r.saver.session() == r.untitled && isFile(r.untitled));
	CHECK(r.bpm() == 120 && r.engine.current().used == 0xffff && recallOpenProject() == r.untitled);
	CHECK(bpmIn(mine) == 140);   // MY BEAT kept
}

std::string bytesOf(const std::string& path) {
	std::ifstream f(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

void put(const std::string& path, const std::string& bytes) {
	fs::create_directories(fs::path(path).parent_path());
	std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
}

// A file that does not load: not half loaded, kept byte for byte under a name of its own,
// and, when it cannot be kept, not written over.
void testUnreadable() {
	const std::string untitled = sndstation::appcfg::userPath("session.lxr");
	const std::string good = freshInstrument()->saveState();
	std::string newer = good;
	newer.replace(0, 5, "LXR 2");
	const std::string torn = good.substr(0, good.find("pat 3 ") + 9);   // cut off in a line
	const std::string garbled = good + "p 1 x\n";

	for (const std::string& bad : {newer, torn, garbled, std::string("LXR 10\n"), std::string()}) {
		auto in = freshInstrument();
		in->setParam(lxr::kIdBpm, 99);
		const std::string before = in->saveState();
		CHECK(!in->loadState(bad));
		CHECK(in->saveState() == before);
	}

	// no file, as on a first run: nothing kept, and a save writes it
	std::error_code ec;
	fs::remove(untitled, ec);
	lxr::LxrInstrument in;
	CHECK(openSession(untitled, in).state == Opened::Missing && !isFile(untitled + ".unreadable"));

	// kept, and never over one kept before
	put(untitled, newer);
	Opened o = openSession(untitled, in);
	CHECK(o.state == Opened::Kept && o.kept == untitled + ".unreadable" && !isFile(untitled));
	CHECK(bytesOf(o.kept) == newer);
	put(untitled, torn);
	o = openSession(untitled, in);
	CHECK(o.state == Opened::Kept && o.kept == untitled + ".unreadable-2" && bytesOf(o.kept) == torn);
	CHECK(bytesOf(untitled + ".unreadable") == newer);

	// New session over an untitled session that was never loaded keeps it too
	{
		put(untitled, garbled);
		Rig r;
		r.saveAs("ELSEWHERE");
		r.app.setScreen(Screen::Project);
		for (int i = 0; i < 9; i++) r.tap(pad::Down);
		r.tap(pad::East);
		r.tap(pad::East);
		r.run();
		CHECK(r.saver.session() == untitled && bpmIn(untitled) == 120);
		CHECK(bytesOf(untitled + ".unreadable-3") == garbled);
	}

	// a folder that cannot be written, as a read-only card: not moved, not written over
	const std::string dir = fs::path(untitled).parent_path().string() + "/locked";
	const std::string locked = dir + "/session.lxr";
	put(locked, newer);
	if (geteuid() != 0) {
		fs::permissions(dir, fs::perms::owner_read | fs::perms::owner_exec);
		o = openSession(locked, in);
		CHECK(o.state == Opened::NotKept && o.kept.empty() && bytesOf(locked) == newer);
		Engine engine;
		App app{engine};
		Saver saver{engine, app, locked, untitled};
		saver.started(o);
		CHECK(!saver.write(locked, good));
		CHECK(bytesOf(locked) == newer);
		// writable again: kept first, then saved
		fs::permissions(dir, fs::perms::owner_all);
		CHECK(saver.write(locked, good));
		CHECK(bytesOf(locked) == good && bytesOf(locked + ".unreadable") == newer);
	}
	fs::remove_all(dir, ec);
	fs::remove(untitled, ec);
}

} // namespace

int main() {
	// in the system's temporary folder ($TMPDIR where it is set)
	std::string tmpl = (fs::temp_directory_path() / "lxr-projects-XXXXXX").string();
	const char* root = mkdtemp(tmpl.data());
	if (!root) {
		std::printf("FAIL: no temporary folder\n");
		return 1;
	}
	setenv("HOME", root, 1);
	setenv("XDG_CONFIG_HOME", (std::string(root) + "/config").c_str(), 1);
	setenv("XDG_DATA_HOME", (std::string(root) + "/data").c_str(), 1);
	sndstation::appcfg::setAppName("lxr");

	testStarter();
	testFiles(root);
	testSwitching();
	testUnreadable();

	std::error_code ec;
	fs::remove_all(root, ec);
	if (failures) {
		std::printf("%d failure(s)\n", failures);
		return 1;
	}
	std::printf("all passed\n");
	return 0;
}
