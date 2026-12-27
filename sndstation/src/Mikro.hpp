// A Maschine Mikro MK2 as LXR's panel (third_party/opsl-drumpad, drumpad.h, says
// what each control does). A voice is one of the seven tracks; the encoder sets the
// selected voice's SOUND-screen parameters.
#pragma once

#include "drumpad.h"

namespace lxrapp {

class App;
class Engine;

class MikroPanel : public opsl::drumpad::DrumHost {
public:
	MikroPanel(App& app, Engine& engine) : app_(app), engine_(engine) {}

	std::string title() override { return "LXR"; }
	int voices() override;
	std::string voiceName(int t) override;
	void trigger(int t) override;   // the device's thread
	int steps(int t) override;
	bool step(int t, int s) override;
	void setStep(int t, int s, bool on) override;
	int playhead(int t) override;
	bool playing() override;
	void setPlaying(bool on) override;
	void restart() override;
	bool muted(int t) override;
	void setMuted(int t, bool on) override;
	int params(int t) override;
	opsl::drumpad::Param param(int t, int p) override;
	void nudge(int t, int p, int delta) override;

	// The unit's other buttons (drumpad.h).
	unsigned features() override;
	void clearVoice(int t) override;
	void clearPattern() override;
	void copyVoice(int from, int to) override;
	int patterns() override;
	int pattern() override;
	void setPattern(int p) override;
	void setLength(int t, int steps) override;
	std::string nudgeSwing(int delta) override;
	std::string nudgeTempo(int delta) override;
	std::string nudgeLevel(int t, int delta) override;
	int favourite(int t, int slot) override;
	void nextView() override;

private:
	App& app_;
	Engine& engine_;
};

} // namespace lxrapp
