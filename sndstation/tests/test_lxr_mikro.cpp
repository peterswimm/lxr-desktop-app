// The Mikro panel against the real app and engine: steps, mute, transport,
// restart, a pad hit from another queue than the UI's, and a voice parameter.
#include <cstdio>
#include <vector>

#include "App.hpp"
#include "Engine.hpp"
#include "Mikro.hpp"
#include "Session.hpp"
#include "mikro_layout_app.h"
#include "launchkey.h"
#include "launchkey_layout_app.h"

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
	MikroPanel mikro{app, engine};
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

	CHECK(mikro.voices() == 7);
	CHECK(mikro.steps(0) > 0);
	CHECK(!mikro.step(1, 3));
	mikro.setStep(1, 3, true);
	settle();
	CHECK(engine.current().step[1][3].on);

	mikro.setMuted(2, true);
	settle();
	CHECK(mikro.muted(2) && (engine.current().muted & 4));

	const int before = engine.current().triggers[3];
	mikro.trigger(3);
	settle();
	CHECK(engine.current().triggers[3] == before + 1);

	mikro.setPlaying(true);
	settle(40);
	CHECK(mikro.playing());
	CHECK(mikro.playhead(0) > 0);
	const int far = mikro.playhead(0);
	mikro.restart();
	settle(1);
	CHECK(mikro.playing());
	CHECK(mikro.playhead(0) < far);
	mikro.setPlaying(false);
	settle();
	CHECK(!mikro.playing());

	CHECK(mikro.params(0) > 8);
	const std::string value = mikro.param(0, 0).value;
	CHECK(!mikro.param(0, 0).name.empty());
	mikro.nudge(0, 0, 3);
	settle();
	CHECK(mikro.param(0, 0).value != value);
	CHECK(mikro.params(6) == mikro.params(5));   // the hihats share one sound

	// the other buttons
	mikro.copyVoice(1, 4);
	settle();
	CHECK(mikro.step(4, 3));
	mikro.clearVoice(4);
	settle();
	CHECK(!mikro.step(4, 3) && mikro.step(1, 3));
	mikro.setLength(1, 12);
	settle();
	CHECK(mikro.steps(1) == 12);
	mikro.setPattern(2);
	settle();
	CHECK(mikro.pattern() == 2 && !mikro.step(1, 3));
	mikro.setPattern(0);
	settle();
	mikro.clearPattern();
	settle();
	CHECK(!mikro.step(1, 3));
	const std::string bpm = mikro.nudgeTempo(0);
	CHECK(mikro.nudgeTempo(3) != bpm);
	CHECK(mikro.nudgeSwing(5) != "");
	for (int tr = 0; tr < 7; tr++)
		for (int slot = 0; slot < 3; slot++) CHECK(mikro.favourite(tr, slot) >= 0);
	CHECK(mikro.param(5, mikro.favourite(5, 2)).name == "Closed");

	opsl::drumpad::Controller controller(mikro);
	std::string why;
	CHECK(controller.setLayout(kMikroLayout, &why));
	opsl::drumpad::LaunchkeyController launchkey(mikro);
	CHECK(launchkey.setLayout(kLaunchkeyLayout, &why));

	if (!failures) std::printf("test_lxr_mikro: ok\n");
	return failures ? 1 : 0;
}
