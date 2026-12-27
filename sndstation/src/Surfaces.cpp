#include "Surfaces.hpp"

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

int SurfaceHost::voices() { return kTracks; }
std::string SurfaceHost::voiceName(int t) { return kName[t]; }
void SurfaceHost::trigger(int t) { engine_.padHit(t); }
int SurfaceHost::steps(int t) { return app_.trackField(t, lxr::kIdTrackLength); }
bool SurfaceHost::step(int t, int s) { return app_.step(t, s).on; }
void SurfaceHost::setStep(int t, int s, bool on) { app_.setStep(t, s, lxr::kIdStepOn, on ? 1 : 0); }
int SurfaceHost::playhead(int t) { return engine_.current().stepIndex[t]; }
bool SurfaceHost::playing() { return engine_.current().running; }
void SurfaceHost::setPlaying(bool on) { app_.setValue(lxr::kIdPlay, on ? 1 : 0); }

// Stop and start reach the engine in order, and a start is from the top.
void SurfaceHost::restart() {
	if (!playing()) return;
	setPlaying(false);
	setPlaying(true);
}

bool SurfaceHost::muted(int t) { return app_.value(lxr::kIdMute0 + static_cast<uint32_t>(t)) != 0; }
void SurfaceHost::setMuted(int t, bool on) {
	app_.setValue(lxr::kIdMute0 + static_cast<uint32_t>(t), on ? 1 : 0);
}

int SurfaceHost::params(int t) {
	int n = 0;
	while (app_.voiceKnob(t, n)) ++n;
	return n;
}

opsl::drumpad::Param SurfaceHost::param(int t, int p) {
	const Knob* k = app_.voiceKnob(t, p);
	if (!k) return {};
	return {k->label, app_.text(k->id, app_.value(k->id))};
}

void SurfaceHost::nudge(int t, int p, int delta) {
	if (!delta) return;   // a nudge of 0 asks; setting even the same value marks the session
	if (const Knob* k = app_.voiceKnob(t, p)) app_.nudgeValue(k->id, delta);
}

unsigned SurfaceHost::features() {
	using namespace opsl::drumpad;
	return kCanErase | kCanClearAll | kCanCopy | kCanPatterns | kCanLength | kCanSwing | kCanTempo |
	       kCanLevel | kCanFavourites | kCanViews;
}

void SurfaceHost::clearVoice(int t) {
	engine_.post({Cmd::ClearTrack, uint8_t(t), uint8_t(engine_.current().pattern)});
	app_.touched();
}

void SurfaceHost::clearPattern() {
	engine_.post({Cmd::ClearPattern, uint8_t(engine_.current().pattern)});
	app_.touched();
}

void SurfaceHost::copyVoice(int from, int to) {
	engine_.post({Cmd::CopyTrack, uint8_t(from), uint8_t(engine_.current().pattern), uint8_t(to)});
	app_.touched();
}

int SurfaceHost::patterns() { return kPatterns; }

// While it plays, the one that is queued.
int SurfaceHost::pattern() {
	const View& v = engine_.current();
	return v.running ? v.pending : v.pattern;
}

void SurfaceHost::setPattern(int p) { app_.setValue(lxr::kIdPattern, p + 1); }
void SurfaceHost::setLength(int t, int steps) { app_.setTrack(t, lxr::kIdTrackLength, steps); }

std::string SurfaceHost::nudgeSwing(int delta) {
	if (delta) app_.nudgeValue(lxr::kIdShuffle, delta);
	return app_.text(lxr::kIdShuffle, app_.value(lxr::kIdShuffle));
}

std::string SurfaceHost::nudgeTempo(int delta) {
	if (delta) app_.nudgeValue(lxr::kIdBpm, delta);
	return app_.text(lxr::kIdBpm, app_.value(lxr::kIdBpm));
}

std::string SurfaceHost::nudgeLevel(int t, int delta) {
	const int p = favourite(t, 0);
	if (p < 0) return {};
	nudge(t, p, delta);
	return param(t, p).value;
}

// Level (the mixer's Volume, the one beside Pan), pitch, decay (the closed or
// open one on the hi-hats).
int SurfaceHost::favourite(int t, int slot) {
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

void SurfaceHost::nextView() {
	const int n = static_cast<int>(Screen::Count);
	app_.setScreen(static_cast<Screen>((static_cast<int>(app_.screen_) + 1) % n));
}

} // namespace lxrapp
