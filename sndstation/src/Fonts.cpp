#include "Fonts.hpp"

#include <SDL2/SDL.h>

#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace lxrapp {

namespace {

std::vector<fs::path> candidates() {
	const char* env = SDL_getenv("LXR_FONT_DIR");
	if (env && *env) return {fs::absolute(env)};
	std::vector<fs::path> dirs;
	if (char* base = SDL_GetBasePath()) {
		const fs::path bin(base);
		SDL_free(base);
		dirs.push_back(bin / ".." / "share" / "lxr" / "fonts");
		dirs.push_back(bin / "fonts");
	}
#ifdef LXR_SOURCE_FONT_DIR
	dirs.emplace_back(LXR_SOURCE_FONT_DIR);
#endif
	return dirs;
}

} // namespace

bool useFuxFonts(fux::fonts::Faces* atkinson, std::string* used, std::string* why) {
	std::vector<std::string> dirs;
	for (const fs::path& c : candidates()) dirs.push_back(c.string());
	return fux::fonts::start(dirs, atkinson, used, why);
}

} // namespace lxrapp
