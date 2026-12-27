#include "Mikro.hpp"

#include "App.hpp"
#include "Engine.hpp"

namespace lxrapp {

namespace {

const char* const kName[kTracks] = {"Drum 1", "Drum 2", "Drum 3", "Snare", "Cymbal", "Closed HH",
                                    "Open HH"};

} // namespace

// The knobs of track t's SOUND pages, in the order the screen pages through them.
const Knob* App::voiceKnob(int t, int index) const {
	for (const Page& page : pages_.voices()[static_cast<size_t>(voiceOfTrack(t))].pages)
		for (const Knob& k : page.knobs)
			if (index-- == 0) return &k;
	return nullptr;
}

int MikroPanel::voices() { return kTracks; }
std::string MikroPanel::voiceName(int t) { return kName[t]; }
void MikroPanel::trigger(int t) { engine_.padHit(t); }
int MikroPanel::steps(int t) { return app_.trackField(t, lxr::kIdTrackLength); }
bool MikroPanel::step(int t, int s) { return app_.step(t, s).on; }
void MikroPanel::setStep(int t, int s, bool on) { app_.setStep(t, s, lxr::kIdStepOn, on ? 1 : 0); }
int MikroPanel::playhead(int t) { return engine_.current().stepIndex[t]; }
bool MikroPanel::playing() { return engine_.current().running; }
void MikroPanel::setPlaying(bool on) { app_.setValue(lxr::kIdPlay, on ? 1 : 0); }

// Stop and start reach the engine in order, and a start is from the top.
void MikroPanel::restart() {
	if (!playing()) return;
	setPlaying(false);
	setPlaying(true);
}

bool MikroPanel::muted(int t) { return app_.value(lxr::kIdMute0 + static_cast<uint32_t>(t)) != 0; }
void MikroPanel::setMuted(int t, bool on) {
	app_.setValue(lxr::kIdMute0 + static_cast<uint32_t>(t), on ? 1 : 0);
}

int MikroPanel::params(int t) {
	int n = 0;
	while (app_.voiceKnob(t, n)) ++n;
	return n;
}

opsl::drumpad::Param MikroPanel::param(int t, int p) {
	const Knob* k = app_.voiceKnob(t, p);
	if (!k) return {};
	return {k->label, app_.text(k->id, app_.value(k->id))};
}

void MikroPanel::nudge(int t, int p, int delta) {
	if (const Knob* k = app_.voiceKnob(t, p)) app_.nudgeValue(k->id, delta);
}

unsigned MikroPanel::features() {
	using namespace opsl::drumpad;
	return kCanErase | kCanClearAll | kCanCopy | kCanPatterns | kCanLength | kCanSwing | kCanTempo |
	       kCanLevel | kCanFavourites | kCanViews;
}

void MikroPanel::clearVoice(int t) {
	engine_.post({Cmd::ClearTrack, uint8_t(t), uint8_t(engine_.current().pattern)});
	app_.touched();
}

void MikroPanel::clearPattern() {
	engine_.post({Cmd::ClearPattern, uint8_t(engine_.current().pattern)});
	app_.touched();
}

void MikroPanel::copyVoice(int from, int to) {
	engine_.post({Cmd::CopyTrack, uint8_t(from), uint8_t(engine_.current().pattern), uint8_t(to)});
	app_.touched();
}

int MikroPanel::patterns() { return kPatterns; }

// While it plays, the one that is queued.
int MikroPanel::pattern() {
	const View& v = engine_.current();
	return v.running ? v.pending : v.pattern;
}

void MikroPanel::setPattern(int p) { app_.setValue(lxr::kIdPattern, p + 1); }
void MikroPanel::setLength(int t, int steps) { app_.setTrack(t, lxr::kIdTrackLength, steps); }

std::string MikroPanel::nudgeSwing(int delta) {
	app_.nudgeValue(lxr::kIdShuffle, delta);
	return app_.text(lxr::kIdShuffle, app_.value(lxr::kIdShuffle));
}

std::string MikroPanel::nudgeTempo(int delta) {
	app_.nudgeValue(lxr::kIdBpm, delta);
	return app_.text(lxr::kIdBpm, app_.value(lxr::kIdBpm));
}

std::string MikroPanel::nudgeLevel(int t, int delta) {
	const int p = favourite(t, 0);
	if (p < 0) return {};
	nudge(t, p, delta);
	return param(t, p).value;
}

// Level (the mixer's Volume, the one beside Pan), pitch, decay (the closed or
// open one on the hi-hats).
int MikroPanel::favourite(int t, int slot) {
	const char* decay = t == 5 ? "Closed" : t == 6 ? "Open" : "Decay";
	const std::string want = slot == 0 ? "Volume" : slot == 1 ? "Coarse" : decay;
	for (int p = 0; const Knob* k = app_.voiceKnob(t, p); p++) {
		if (want != k->label) continue;
		const Knob* next = app_.voiceKnob(t, p + 1);
		if (slot == 0 && !(next && std::string("Pan") == next->label)) continue;
		return p;
	}
	return -1;
}

void MikroPanel::nextView() {
	const int n = static_cast<int>(Screen::Count);
	app_.setScreen(static_cast<Screen>((static_cast<int>(app_.screen_) + 1) % n));
}

} // namespace lxrapp
