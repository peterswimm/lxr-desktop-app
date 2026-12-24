// The starter set: sixteen patterns of our own on the init kit, four each of house,
// techno, breakbeat and electro, and the read-only projects made of them that the
// project list offers beside a person's own. Written here, in code, so they need no
// file in the package and every build has the same ones.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "LxrInstrument.hpp"

namespace lxrapp {

constexpr int kStarterPatterns = 16;

struct StarterProject {
	std::string name;   // as the list shows it, and the name a copy is saved under
	double bpm;
	int first, count;   // its patterns in the starter set, put in slots 1.. of the project
};

// "STARTER SET" (all sixteen, what a new session starts with), then one per style.
const std::vector<StarterProject>& starterProjects();

// The name of starter pattern `i` (0-15), as "House 2".
std::string starterPatternName(int i);

// Write starter pattern `i` into pattern slot `slot`, replacing what was there.
void writeStarterPattern(lxr::LxrInstrument& in, int i, int slot);

// A starter project as an instrument: the init kit, its patterns and tempo, the app's
// settings.
std::unique_ptr<lxr::LxrInstrument> starterInstrument(const StarterProject& p);

} // namespace lxrapp
