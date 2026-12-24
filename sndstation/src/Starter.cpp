#include "Starter.hpp"

#include "Session.hpp"

namespace lxrapp {

namespace {

// One pattern as a grid: a row per track (Drum 1, Drum 2, Drum 3, Snare, Cymbal,
// Closed hihat, Open hihat), a character per step. A row's length is the track's
// length, so a short row runs against the others (a polymeter).
//   .  off
//   x  on, at full velocity
//   a  on, at 100
//   o  on, at 70: a ghost note
struct Grid {
	const char* name;
	const char* rows[7];
	int shuffle;   // the pattern's own shuffle, 0-127
};

const Grid kGrids[kStarterPatterns] = {
	// House, 124
	{"House 1",   // the demo beat every session used to start with: four on the floor
	 {"x...x...x...x...", "................", "................", "....x.......x...",
	  "................", "x.o.x.o.x.o.x...", "..............x."},
	 0},
	{"House 2",
	 {"x...x...x...x...", "................", "...a.......a..o.", "....x.......x...",
	  "................", "xo.oxo.oxo.oxo.o", "..x...x...x...x."},
	 0},
	{"House 3",   // a build: the snare rolls into the bar line
	 {"x...x...x...x...", "................", "...a.......a....", "....x...o.a.xaxx",
	  "................", "xoxoxoxoxoxoxo..", "..............x."},
	 0},
	{"House 4",   // the kick drops out
	 {"................", "................", "x..a..a...a..a..", "............x...",
	  "................", "x...x.o.x...x.o.", "..x.......x....."},
	 0},
	// Techno, 132
	{"Techno 1",
	 {"x...x...x...x...", "..o...o...o...o.", "................", "................",
	  "................", "xa.axa.axa.axa.a", "..x...x...x...x."},
	 0},
	{"Techno 2",
	 {"x...x...x...x...", "..o...o...o...o.", "...o..o....o..o.", "....a.......a...",
	  "x...............", "xa.axa.axa.axa.a", "..x...x...x...x."},
	 0},
	{"Techno 3",   // Drum 3 in threes and Drum 2 in fives, against the four
	 {"x...x...x...x...", "o..o.", "a..", "................",
	  "................", "x.x.x.x.x.x.x.x.", "................"},
	 0},
	{"Techno 4",   // the kick drops out, the rumble stays
	 {"................", "o.o.o.o.o.o.o.oa", "................", "............a.a.",
	  "................", "xa.axa.axa.axa.a", "..x...x...x...x."},
	 0},
	// Breakbeat, 136
	{"Breakbeat 1",
	 {"x.........x.....", "................", "................", "....x..o.o..x..o",
	  "................", "x.a.x.a.x.a.x.a.", "................"},
	 0},
	{"Breakbeat 2",
	 {"x.a.......xa....", "................", "................", "....x.o.....x.o.",
	  "................", "x.ax..a.x.ax..a.", ".......x.....x.."},
	 0},
	{"Breakbeat 3",   // two bars
	 {"x.........x.....x.a.......x..a..", "................................",
	  "................................", "....x..o.o..x..o....x..o.o..x.xa",
	  "x...............................", "x.a.x.a.x.a.x.a.x.a.x.a.x.a.x.a.",
	  "................................"},
	 0},
	{"Breakbeat 4",   // a fill
	 {"x.....x.....x...", "........a.a.....", "........a...a...", "..o.x.o.xoxoxaxx",
	  "................", "x.a.x.a.........", "................"},
	 0},
	// Electro, 124
	{"Electro 1",
	 {"x.....x...x.....", "................", "...a.......a....", "....x.......x...",
	  "................", "xoxoxoxoxoxoxoxo", "................"},
	 0},
	{"Electro 2",
	 {"x..x..x...x..x..", "................", "................", "....x.......x...",
	  "................", "x.a.x.a.x.a.x...", "..............x."},
	 0},
	{"Electro 3",   // swung
	 {"x.....x.x.....x.", ".......a......a.", "................", "....x.......x..o",
	  "................", "xoxoxoxoxoxoxoxo", "................"},
	 40},
	{"Electro 4",   // a fill
	 {"x.....x...x..x.x", "........a..a..a.", "..........a..a..", "....x...a.a.xaxx",
	  "................", "xoxoxoxo........", "................"},
	 0},
};

} // namespace

const std::vector<StarterProject>& starterProjects() {
	static const std::vector<StarterProject> kProjects = {
		{"STARTER SET", 120, 0, 16}, {"HOUSE", 124, 0, 4},     {"TECHNO", 132, 4, 4},
		{"BREAKBEAT", 136, 8, 4},    {"ELECTRO", 124, 12, 4},
	};
	return kProjects;
}

std::string starterPatternName(int i) { return i >= 0 && i < kStarterPatterns ? kGrids[i].name : ""; }

void writeStarterPattern(lxr::LxrInstrument& in, int i, int slot) {
	if (i < 0 || i >= kStarterPatterns) return;
	lxr::LxrSeq& s = in.seq();
	const Grid& g = kGrids[i];
	for (int t = 0; t < 7; t++) {
		s.clearTrack(t, slot);
		int len = 0;
		for (const char* c = g.rows[t]; *c; ++c, ++len) {
			if (*c == '.') continue;
			s.setMainStep(slot, t, len, 1);
			if (*c == 'a') s.setStepField(slot, t, len, 0, 100);
			else if (*c == 'o') s.setStepField(slot, t, len, 0, 70);
		}
		if (len != 16) s.setTrackLengthOf(slot, t, len);
	}
	s.setPatShuffle(slot, g.shuffle);
}

std::unique_ptr<lxr::LxrInstrument> starterInstrument(const StarterProject& p) {
	auto in = std::make_unique<lxr::LxrInstrument>();
	for (int k = 0; k < p.count; k++) writeStarterPattern(*in, p.first + k, k);
	in->setParam(lxr::kIdBpm, p.bpm);
	applyAppSettings(*in);
	return in;
}

} // namespace lxrapp
