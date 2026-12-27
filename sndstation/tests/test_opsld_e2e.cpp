// LXR against the real control-surface service with fake surfaces (opsl's
// drivers/opsld and its tests/fakes.h): a pad on a surface, in steps mode, turns
// a step, and the session LXR saves has it. No unit is opened. Built only with
// -DLXR_OPSL_DIR=<opsl checkout>.
//
//     test_opsld_e2e path/to/lxr
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "Engine.hpp"
#include "Session.hpp"

static int failures = 0;
#define CHECK(x)                                                    \
	do {                                                            \
		if (!(x)) {                                                 \
			std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); \
			++failures;                                             \
		}                                                           \
	} while (0)

#include "fakes.h"

namespace mikro = opsl::mikro;

static void press(opsl::drumpad::Controller& c, int button) {
	for (const bool down : {true, false}) {
		uint8_t r[6] = {uint8_t(mikro::kButtonReport)};
		if (down) r[mikro::kButtonBits[button] / 8] |= uint8_t(1 << (mikro::kButtonBits[button] % 8));
		c.feed(r, sizeof r);
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
}

static void pad(opsl::drumpad::Controller& c, int i) {
	for (const int pressure : {2000, 0}) {
		const int w = mikro::kPadKeys[i] << 12 | pressure;
		const uint8_t r[] = {uint8_t(mikro::kPadReport), uint8_t(w & 255), uint8_t(w >> 8)};
		c.feed(r, sizeof r);
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
	}
}

// Voice 0's second step (pad 13) in this instrument, as the engine has it. (Not
// through SurfaceHost: the app's copy of drum_host.h and the service's must not
// meet in one file.)
static bool secondStep(lxrapp::Engine& engine) {
	engine.setSampleRate(48000);
	std::vector<float> buf(2 * 512);
	for (int i = 0; i < 4; i++) engine.render(buf.data(), 512);
	engine.view();
	return engine.current().step[0][1].on;
}

int main(int argc, char** argv) {
	namespace fs = std::filesystem;
	if (argc != 2) return 2;
	char made[] = "/tmp/lxr-e2e-XXXXXX";
	if (!::mkdtemp(made)) return 2;
	const std::string dir = made, session = dir + "/session.lxr";
	fs::create_directories(dir + "/home");

	bool before = false;
	{
		lxrapp::Engine engine;
		lxrapp::starterSet(engine.instrument());
		lxrapp::applyAppSettings(engine.instrument());
		before = secondStep(engine);
	}

	fakes::Factory factory;
	factory.layouts = OPSL_ROOT "/layouts";
	// The service holds LXR's mappings.
	CHECK(!opsl::service::loadLayouts(factory.layouts, "", "lxr").mikro.empty());
	CHECK(!opsl::service::loadLayouts(factory.layouts, "", "lxr").launchkey.empty());
	opsl::service::Server server{factory, dir + "/s", dir + "/claim"};
	std::string error;
	CHECK(server.open(error));
	std::thread thread([&] { server.run(); });

	const pid_t app = ::fork();
	if (app == 0) {
		::setenv("HOME", (dir + "/home").c_str(), 1);
		::setenv("XDG_CONFIG_HOME", (dir + "/home/.config").c_str(), 1);
		::setenv("XDG_DATA_HOME", (dir + "/home/.local/share").c_str(), 1);
		::setenv("OPSL_SOCKET", (dir + "/s").c_str(), 1);
		::setenv("SDL_VIDEODRIVER", "dummy", 1);
		::setenv("SDL_AUDIODRIVER", "dummy", 1);
		::setenv("AUDIODEV", "null", 1);
		::execl(argv[1], argv[1], "--new", "--session", session.c_str(), static_cast<char*>(nullptr));
		::_exit(127);
	}
	CHECK(app > 0);
	CHECK(fakes::eventually([&] { return factory.started("lxr"); }));
	CHECK(factory.drawn("lxr", 10));  // its state has come
	if (fakes::Fake* f = factory.of("lxr")) {
		press(*f->mikro, mikro::kPadMode);
		pad(*f->mikro, 13);
		CHECK(factory.drawn("lxr", 10));
	}
	int status = 0;
	if (app > 0) {
		::kill(app, SIGTERM);
		CHECK(::waitpid(app, &status, 0) == app);
		CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	}

	{
		lxrapp::Engine engine;
		CHECK(lxrapp::openSession(session, engine.instrument()).state == lxrapp::Opened::Loaded);
		CHECK(secondStep(engine) != before);
	}

	server.stop();
	thread.join();
	std::error_code ec;
	fs::remove_all(dir, ec);
	std::printf("%s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
