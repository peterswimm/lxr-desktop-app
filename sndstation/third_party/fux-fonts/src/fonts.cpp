#include <fux/fonts.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <sndstation/gfx.h>
#include <sndstation/nlohmann.h>
#include <sndstation/style.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fux::fonts {
namespace fs = std::filesystem;

namespace {

std::string env(const char* name) {
    const char* v = SDL_getenv(name);
    return v ? v : "";
}

std::string home() {
    std::string h = env("HOME");
    return h.empty() ? env("USERPROFILE") : h;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}

// SDL_ttf is counted: each Init is matched by a Quit, so this leaves the
// SDK's own use of it as it found it.
struct Ttf {
    bool ok = TTF_Init() == 0;
    ~Ttf() {
        if (ok) TTF_Quit();
    }
};

bool isFontFile(const fs::path& p) {
    const std::string e = lower(p.extension().string());
    return e == ".ttf" || e == ".otf" || e == ".ttc";
}

// A face someone could read the app in: it has Latin letters and figures.
// An emoji or a symbol font opens but draws none of them.
bool readable(TTF_Font* f) {
    for (Uint32 c : {Uint32('A'), Uint32('a'), Uint32('0')})
        if (!TTF_GlyphIsProvided32(f, c)) return false;
    return true;
}

struct Face {
    std::string file, style;
    bool fixed = false;
};

bool italic(const std::string& style) {
    const std::string s = lower(style);
    return s.find("italic") != std::string::npos || s.find("oblique") != std::string::npos;
}

bool regularStyle(const std::string& style) {
    const std::string s = lower(style);
    return s == "regular" || s == "book" || s == "roman" || s == "normal";
}

}  // namespace

bool opens(const std::string& file) {
    Ttf ttf;
    if (!ttf.ok || file.empty()) return false;
    TTF_Font* f = TTF_OpenFont(file.c_str(), 12);
    if (!f) return false;
    TTF_CloseFont(f);
    return true;
}

bool findAtkinson(const std::vector<std::string>& dirs, Faces* out, std::string* dir,
                  std::string* why) {
    std::string tried;
    for (const auto& c : dirs) {
        std::error_code ec;
        fs::path d = fs::weakly_canonical(fs::absolute(c), ec);
        if (ec) d = fs::path(c).lexically_normal();
        std::string problem;
        for (const char* f : {kSansFile, kBoldFile, kMonoFile}) {
            const fs::path p = d / f;
            if (!fs::is_regular_file(p, ec)) problem = p.string() + " is not there";
            else if (!opens(p.string())) problem = p.string() + " will not open";
            if (!problem.empty()) break;
        }
        if (!problem.empty()) {
            tried += "\n  " + problem;
            continue;
        }
        if (out) *out = {(d / kSansFile).string(), (d / kBoldFile).string(), (d / kMonoFile).string()};
        if (dir) *dir = d.string();
        return true;
    }
    if (why)
        *why = std::string("no Fux Capacity faces (") + kSansFile + ", " + kBoldFile + ", " + kMonoFile +
               "):" + tried;
    return false;
}

std::string userDir() {
    const std::string data = env("XDG_DATA_HOME");
    if (!data.empty()) return (fs::path(data) / "fonts").string();
    return (fs::path(home()) / ".local" / "share" / "fonts").string();
}

std::vector<std::string> systemDirs() {
    std::vector<std::string> all;
#if defined(_WIN32)
    const std::string win = env("WINDIR");
    if (!win.empty()) all.push_back((fs::path(win) / "Fonts").string());
#elif defined(__APPLE__)
    all = {(fs::path(home()) / "Library" / "Fonts").string(), "/Library/Fonts", "/System/Library/Fonts"};
#else
    all = {"/usr/local/share/fonts", "/usr/share/fonts"};
#endif
    std::vector<std::string> there;
    std::error_code ec;
    for (const auto& d : all)
        if (fs::is_directory(d, ec)) there.push_back(d);
    return there;
}

std::vector<Family> scan(const std::vector<std::string>& dirs, const Faces& atkinson) {
    std::vector<Family> out{{kAtkinson, atkinson, true}};
    Ttf ttf;
    if (!ttf.ok) return out;

    std::map<std::string, std::vector<Face>> byName;
    for (const auto& d : dirs) {
        std::error_code ec;
        fs::recursive_directory_iterator it(d, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec) || !isFontFile(it->path())) continue;
            const std::string file = it->path().string();
            TTF_Font* f = TTF_OpenFont(file.c_str(), 12);
            if (!f) continue;
            const char* fam = TTF_FontFaceFamilyName(f);
            const char* sty = TTF_FontFaceStyleName(f);
            const std::string name = fam ? fam : "";
            const std::string low = lower(name);
            // Never JetBrains; Atkinson is the app's own and already first; a
            // name starting with "." is the system's own (macOS's .SF NS, .LastResort).
            if (!name.empty() && name[0] != '.' && low.find("jetbrains") == std::string::npos &&
                low.rfind("atkinson hyperlegible", 0) != 0 && readable(f))
                byName[name].push_back({file, sty ? sty : "", TTF_FontFaceIsFixedWidth(f) != 0});
            TTF_CloseFont(f);
        }
    }

    std::vector<Family> found;
    for (auto& [name, faces] : byName) {
        std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.file < b.file; });
        const Face* regular = nullptr;
        const Face* bold = nullptr;
        for (const auto& f : faces) {
            if (italic(f.style)) continue;
            if (!regular && regularStyle(f.style)) regular = &f;
            if (!bold && lower(f.style) == "bold") bold = &f;
        }
        // No face called Regular: the upright one with the shortest style name
        // that is not its Bold ("Medium" before "Semibold Condensed").
        if (!regular)
            for (const auto& f : faces)
                if (!italic(f.style) && &f != bold && (!regular || f.style.size() < regular->style.size()))
                    regular = &f;
        if (!regular) continue;  // italic only
        Family fam{name, {regular->file, (bold ? bold : regular)->file, atkinson.mono}, false};
        if (regular->fixed) fam.faces.mono = regular->file;
        found.push_back(std::move(fam));
    }
    std::sort(found.begin(), found.end(),
              [](const Family& a, const Family& b) { return lower(a.name) < lower(b.name); });
    out.insert(out.end(), found.begin(), found.end());
    return out;
}

namespace {
fs::path choiceFile() {
    const std::string cfg = env("XDG_CONFIG_HOME");
    const fs::path base = cfg.empty() ? fs::path(home()) / ".config" : fs::path(cfg);
    return base / "fux-capacity" / "fonts.json";
}
}  // namespace

std::string loadChoice() {
    std::ifstream in(choiceFile());
    if (!in) return "";
    std::stringstream text;
    text << in.rdbuf();
    const auto j = nlohmann::json::parse(text.str(), nullptr, false, true);
    if (j.is_discarded() || !j.is_object() || !j.contains("family") || !j["family"].is_string()) {
        std::fprintf(stderr, "fux-fonts: %s is not a font choice; drawing in %s\n", choiceFile().string().c_str(),
                     kAtkinson);
        return "";
    }
    const std::string family = j["family"];
    return family == kAtkinson ? "" : family;
}

bool saveChoice(const std::string& family, std::string* why) {
    const fs::path file = choiceFile();
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    if (ec) {
        if (why) *why = file.parent_path().string() + ": " + ec.message();
        return false;
    }
    const fs::path tmp = file.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        out << nlohmann::json{{"family", family.empty() ? std::string(kAtkinson) : family}}.dump(2) << "\n";
        if (!out) {
            if (why) *why = tmp.string() + " could not be written";
            return false;
        }
    }
    fs::rename(tmp, file, ec);
    if (ec) {
        if (why) *why = file.string() + ": " + ec.message();
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

Faces resolve(const std::string& choice, const std::vector<Family>& families, const Faces& atkinson,
              std::string* note) {
    if (choice.empty() || choice == kAtkinson) return atkinson;
    for (const auto& f : families)
        if (f.name == choice) return f.faces;
    if (note) *note = choice + " is not on this machine; drawing in " + kAtkinson;
    return atkinson;
}

Faces apply(const Faces& want, const Faces& atkinson, SDL_Renderer* live) {
    Faces set = want;
    if (!opens(set.sans)) set.sans = atkinson.sans;
    if (!opens(set.bold)) set.bold = atkinson.bold;
    if (!opens(set.mono)) set.mono = atkinson.mono;
    auto s = sndstation::style();
    s.font.sans = set.sans;
    s.font.bold = set.bold;
    s.font.mono = set.mono;
    sndstation::setStyle(s);
    if (live) {
        sndstation::gfx::shutdown();
        if (!sndstation::gfx::init(live)) std::fprintf(stderr, "fux-fonts: the fonts did not load again\n");
    }
    return set;
}

bool start(const std::vector<std::string>& dirs, Faces* atkinson, std::string* used, std::string* why) {
    Faces atk;
    if (!findAtkinson(dirs, &atk, nullptr, why)) return false;
    if (atkinson) *atkinson = atk;
    const std::string choice = loadChoice();
    std::string name = kAtkinson;
    Faces faces = atk;
    if (!choice.empty()) {
        std::vector<std::string> where{userDir()};
        for (const auto& d : systemDirs()) where.push_back(d);
        std::string note;
        faces = resolve(choice, scan(where, atk), atk, &note);
        if (note.empty()) name = choice;
        else std::fprintf(stderr, "fux-fonts: %s\n", note.c_str());
    }
    apply(faces, atk, nullptr);
    if (used) *used = name;
    return true;
}

}  // namespace fux::fonts
