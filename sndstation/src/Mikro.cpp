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

} // namespace lxrapp
