// What the control surfaces see, against the real app and engine: steps, mute, transport,
// restart, a pad hit from another queue than the UI's, and a voice parameter.
#include <cstdio>
#include <vector>

#include "App.hpp"
#include "Engine.hpp"
#include "Surfaces.hpp"
#include "Session.hpp"

using namespace lxrapp;

static int failures = 0;
#define CHECK(cond)                                                    \
	do {                                                               \
		if (!(cond)) {                                                 \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                                \
		}                                                              \
	} while (0)

int main() {
	Engine engine;
	App app{engine};
	SurfaceHost host{app, engine};
	applyAppSettings(engine.instrument());
	engine.setSampleRate(48000);
	uint32_t now = 1000;
	const auto settle = [&](int blocks = 4) {
		std::vector<float> buf(2 * 512);
		for (int i = 0; i < blocks; i++) engine.render(buf.data(), 512);
		now += 500;   // past what the app stands in for the engine
		app.frame(now);
	};
	settle();

	CHECK(host.voices() == 7);
	// the link asks what there is with a nudge of 0, every frame: nothing changes
	for (int t = 0; t < host.voices(); t++) host.nudgeLevel(t, 0), host.nudge(t, 0, 0);
	host.nudgeSwing(0), host.nudgeTempo(0);
	CHECK(!app.unsaved());
	CHECK(host.steps(0) > 0);
	CHECK(!host.step(1, 3));
	host.setStep(1, 3, true);
	settle();
	CHECK(engine.current().step[1][3].on);

	host.setMuted(2, true);
	settle();
	CHECK(host.muted(2) && (engine.current().muted & 4));

	const int before = engine.current().triggers[3];
	host.trigger(3);
	settle();
	CHECK(engine.current().triggers[3] == before + 1);

	host.setPlaying(true);
	settle(40);
	CHECK(host.playing());
	CHECK(host.playhead(0) > 0);
	const int far = host.playhead(0);
	host.restart();
	settle(1);
	CHECK(host.playing());
	CHECK(host.playhead(0) < far);
	host.setPlaying(false);
	settle();
	CHECK(!host.playing());

	CHECK(host.params(0) > 8);
	const std::string value = host.param(0, 0).value;
	CHECK(!host.param(0, 0).name.empty());
	host.nudge(0, 0, 3);
	settle();
	CHECK(host.param(0, 0).value != value);
	CHECK(host.params(6) == host.params(5));   // the hihats share one sound

	// the other buttons
	host.copyVoice(1, 4);
	settle();
	CHECK(host.step(4, 3));
	host.clearVoice(4);
	settle();
	CHECK(!host.step(4, 3) && host.step(1, 3));
	host.setLength(1, 12);
	settle();
	CHECK(host.steps(1) == 12);
	host.setPattern(2);
	settle();
	CHECK(host.pattern() == 2 && !host.step(1, 3));
	host.setPattern(0);
	settle();
	host.clearPattern();
	settle();
	CHECK(!host.step(1, 3));
	const std::string bpm = host.nudgeTempo(0);
	CHECK(host.nudgeTempo(3) != bpm);
	CHECK(host.nudgeSwing(5) != "");
	for (int tr = 0; tr < 7; tr++)
		for (int slot = 0; slot < 3; slot++) CHECK(host.favourite(tr, slot) >= 0);
	CHECK(host.param(5, host.favourite(5, 2)).name == "Closed");

	if (!failures) std::printf("test_lxr_surfaces: ok\n");
	return failures ? 1 : 0;
}
