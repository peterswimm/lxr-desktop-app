// opsl_link.h. The messages are those of schemas/app.schema.json.
// SPDX-License-Identifier: Unlicense
#include "opsl_link.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "json.h"
#include "socket_path.h"

namespace opsl::link {

using json::Value;

namespace {

constexpr size_t kMostLine = 4 << 20;    // of one message, as the protocol has it
constexpr size_t kMostUnsent = 8 << 20;  // past this the service has stopped reading
constexpr size_t kMostWaiting = 4096;    // messages for a poll() that does not come
constexpr int kFirstRetry = 100, kLastRetry = 2000;  // milliseconds
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;  // SO_NOSIGPIPE instead
#endif

void prepare(int fd) {
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
}

int dial(const std::string& path) {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof address.sun_path) return -1;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    prepare(fd);
#ifdef SO_NOSIGPIPE
    const int on = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    // The peer is checked: what is said here goes to this user's service alone.
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0 || !service::sameUser(fd)) {
        ::close(fd);
        return -1;
    }
    return fd;
}

// A field of a message, if it is there and of the right kind.
std::string word(const Value& m, const char* key) {
    const Value* f = m.get(key);
    return f && f->type == Value::String ? f->text : std::string();
}
int whole(const Value& m, const char* key, int otherwise = -1) {
    const Value* f = m.get(key);
    if (!f || f->type != Value::Number) return otherwise;
    return int(std::clamp(f->number, -1e9, 1e9));
}
bool truth(const Value& m, const char* key) {
    const Value* f = m.get(key);
    return f && f->type == Value::Bool && f->number != 0;
}

std::string number(double x) {
    if (!std::isfinite(x)) x = 0;
    char out[32];
    std::snprintf(out, sizeof out, "%.17g", x);
    return out;
}

const char* boolean(bool on) { return on ? "true" : "false"; }

// ---- RFC 8785 and SHA-256, for shape_hash

// ECMAScript's Number::toString.
std::string shortest(double x) {
    if (x == 0) return "0";
    char out[40];
    for (int precision = 0; precision <= 16; ++precision) {
        std::snprintf(out, sizeof out, "%.*e", precision, std::fabs(x));
        if (std::strtod(out, nullptr) == std::fabs(x)) break;
    }
    std::string digits;
    const char* at = out;
    for (; *at && *at != 'e'; ++at)
        if (*at >= '0' && *at <= '9') digits += *at;
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    const int k = int(digits.size()), n = std::atoi(at + 1) + 1;  // x = 0.digits * 10^n
    std::string s;
    if (k <= n && n <= 21) s = digits + std::string(size_t(n - k), '0');
    else if (0 < n && n <= 21) s = digits.substr(0, size_t(n)) + "." + digits.substr(size_t(n));
    else if (-6 < n && n <= 0) s = "0." + std::string(size_t(-n), '0') + digits;
    else
        s = digits.substr(0, 1) + (k > 1 ? "." + digits.substr(1) : "") + (n > 0 ? "e+" : "e-") +
            std::to_string(std::abs(n - 1));
    return x < 0 ? "-" + s : s;
}

std::string canonicalString(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') out += '\\', out += c;
        else if (c == '\b') out += "\\b";
        else if (c == '\f') out += "\\f";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (u < 32) {
            char escaped[8];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", unsigned(u));
            out += escaped;
        } else out += c;
    }
    return out + '"';
}

std::string canonical(const Value& v) {
    switch (v.type) {
        case Value::Null: return "null";
        case Value::Bool: return boolean(v.number != 0);
        case Value::Number: return shortest(v.number);
        case Value::String: return canonicalString(v.text);
        default: break;
    }
    const bool object = v.type == Value::Object;
    std::vector<std::pair<std::string, const Value*>> members;
    for (const auto& m : v.members) members.emplace_back(m.first, &m.second);
    if (object)
        std::stable_sort(members.begin(), members.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string out;
    for (const auto& [key, member] : members)
        out += (out.empty() ? "" : ",") + (object ? canonicalString(key) + ":" : "") + canonical(*member);
    return (object ? "{" : "[") + out + (object ? "}" : "]");
}

std::string sha256(const std::string& text) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string data = text + char(0x80);
    while (data.size() % 64 != 56) data += char(0);
    for (int i = 7; i >= 0; --i) data += char((uint64_t(text.size()) * 8) >> (8 * i));
    const auto rotate = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t at = 0; at < data.size(); at += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = 0;
            for (int b = 0; b < 4; ++b) w[i] = (w[i] << 8) | static_cast<unsigned char>(data[at + size_t(4 * i + b)]);
        }
        for (int i = 16; i < 64; ++i)
            w[i] = w[i - 16] + w[i - 7] + (rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3)) +
                   (rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10));
        uint32_t v[8];
        std::copy(h, h + 8, v);
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = v[7] + (rotate(v[4], 6) ^ rotate(v[4], 11) ^ rotate(v[4], 25)) +
                                ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            const uint32_t t2 = (rotate(v[0], 2) ^ rotate(v[0], 13) ^ rotate(v[0], 22)) +
                                ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int j = 7; j > 0; --j) v[j] = v[j - 1];
            v[4] += t1;
            v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; ++i) h[i] += v[i];
    }
    std::string out;
    char part[9];
    for (const uint32_t x : h) {
        std::snprintf(part, sizeof part, "%08x", unsigned(x));
        out += part;
    }
    return out;
}

}  // namespace

std::string withShapeHash(const std::string& device) {
    Value doc;
    if (!json::parse(device, doc) || doc.type != Value::Object || doc.get("shape_hash")) return device;
    Value shape;
    shape.type = Value::Object;
    for (const char* key : {"kind", "identity", "capabilities", "transforms", "adapters", "params"})
        if (const Value* f = doc.get(key)) shape.members.emplace_back(key, *f);
    std::string out = device.substr(0, device.rfind('}'));
    return out + (doc.members.empty() ? "" : ",") + "\"shape_hash\":\"sha256:" + sha256(canonical(shape)) + "\"}";
}

std::string quoted(const std::string& text) {
    std::string clean;
    for (size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const size_t n = lead < 0x80 ? 1 : (lead >> 5) == 6 && lead > 0xC1 ? 2 : (lead >> 4) == 14 ? 3
                         : (lead >> 3) == 30 && lead < 0xF5                  ? 4
                                                                             : 0;
        bool good = n > 0 && i + n <= text.size();
        for (size_t j = 1; good && j < n; ++j) good = (static_cast<unsigned char>(text[i + j]) >> 6) == 2;
        if (good && n > 2) {  // no overlong forms, no surrogates, nothing past U+10FFFF
            const auto next = static_cast<unsigned char>(text[i + 1]);
            good = !(lead == 0xE0 && next < 0xA0) && !(lead == 0xED && next > 0x9F) &&
                   !(lead == 0xF0 && next < 0x90) && !(lead == 0xF4 && next > 0x8F);
        }
        if (good) clean.append(text, i, n);
        else clean += '?';
        i += good ? n : 1;
    }
    return json::quote(clean);
}

std::string slug(const std::string& name, const std::string& fallback) {
    std::string out;
    bool gap = false;
    for (char c : name) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') {
            if (gap) out += '-';
            out += c;
            gap = false;
        } else gap = true;
    }
    const size_t from = out.find_first_not_of("-.");
    if (from == std::string::npos) return fallback;
    return out.substr(from, out.find_last_not_of("-.") - from + 1);
}

// ---- the connection

struct Link::Impl {
    Link& owner;
    std::thread thread;
    std::atomic<bool> quit{false}, welcomed{false}, active{false};
    int wake[2] = {-1, -1};

    std::mutex mutex;  // the next four
    std::string unsent;
    std::vector<std::string> waiting;
    unsigned connection = 0;  // counts them
    bool up = false;

    unsigned reported = 0;  // poll()'s: the connection said hello on

    explicit Impl(Link& link) : owner(link) {}

    void poke() {
        const char byte = 0;
        if (::write(wake[1], &byte, 1) < 0) return;  // full: a turn is coming anyway
    }
    void drain() {
        char out[256];
        while (::read(wake[0], out, sizeof out) > 0) {}
    }

    void run() {
        int retry = kFirstRetry;
        while (!quit) {
            const int fd = dial(owner.m_options.socket.empty() ? service::socketPath() : owner.m_options.socket);
            if (fd >= 0) {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    unsent.clear();
                    waiting.clear();
                    ++connection;
                    up = true;
                }
                owner.woken();
                serve(fd);
                if (welcomed) retry = kFirstRetry;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    up = false;
                }
                welcomed = active = false;
                ::close(fd);
            }
            // Until it is time again, or stop().
            pollfd p{wake[0], POLLIN, 0};
            if (!quit && ::poll(&p, 1, retry) > 0) drain();
            retry = std::min(retry * 2, kLastRetry);
        }
    }

    void serve(int fd) {
        std::string in, sending;
        while (!quit) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                sending += unsent;
                unsent.clear();
            }
            if (sending.size() > kMostUnsent) return;
            pollfd p[2] = {{fd, short(POLLIN | (sending.empty() ? 0 : POLLOUT)), 0}, {wake[0], POLLIN, 0}};
            if (::poll(p, 2, -1) < 0 && errno != EINTR) return;
            if (p[1].revents) drain();
            if (p[0].revents & POLLOUT) {
                const ssize_t n = ::send(fd, sending.data(), sending.size(), kSendFlags);
                if (n > 0) sending.erase(0, size_t(n));
                else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return;
            }
            if (p[0].revents & (POLLIN | POLLHUP | POLLERR)) {
                char buffer[8192];
                const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
                if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) return;
                if (n < 0) continue;
                in.append(buffer, size_t(n));
                size_t start = 0;
                for (size_t end; (end = in.find('\n', start)) != std::string::npos; start = end + 1)
                    take(in.substr(start, end - start));
                in.erase(0, start);
                if (in.size() > kMostLine) return;
            }
        }
    }

    void take(std::string line) {
        Value m;
        if (!json::parse(line, m) || m.type != Value::Object) return;
        const std::string type = word(m, "type");
        if (type == "trigger") {
            if (const int voice = whole(m, "voice"); voice >= 0) owner.triggered(voice);
        } else if (type == "welcome") {
            welcomed = true;
        } else if (type == "active") {
            active = truth(m, "active");
        } else if (type == "error") {
            std::fprintf(stderr, "opsl-link: %s: %s\n", owner.m_app.c_str(), word(m, "text").c_str());
        } else if (type == "set" || type == "nudge" || type == "action") {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (waiting.size() < kMostWaiting) waiting.push_back(std::move(line));
            }
            owner.woken();
        }
    }
};

Link::Link(std::string app, Options options)
    : m_app(std::move(app)), m_options(std::move(options)), m_impl(std::make_unique<Impl>(*this)) {}

Link::~Link() { stop(); }  // the classes below have stopped already

void Link::start() {
    Impl& s = *m_impl;
    if (s.thread.joinable() || ::pipe(s.wake) != 0) return;
    prepare(s.wake[0]);
    prepare(s.wake[1]);
    s.quit = false;
    s.thread = std::thread([&s] { s.run(); });
}

void Link::stop() {
    Impl& s = *m_impl;
    if (!s.thread.joinable()) return;
    s.quit = true;
    s.poke();
    s.thread.join();
    ::close(s.wake[0]);
    ::close(s.wake[1]);
    s.wake[0] = s.wake[1] = -1;
}

void Link::poll() {
    Impl& s = *m_impl;
    std::vector<std::string> messages;
    unsigned connection;
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.up) return;
        messages.swap(s.waiting);
        connection = s.connection;
    }
    for (const std::string& message : messages) received(message);
    std::string out;
    report(connection != s.reported, out);
    s.reported = connection;
    if (out.empty()) return;
    {
        // Not to a later connection, which has had no hello.
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.up || s.connection != connection) return;
        s.unsent += out;
    }
    s.poke();
}

bool Link::connected() const { return m_impl->welcomed; }
bool Link::active() const { return m_impl->active; }

// ---- what changed

namespace {

// The fields of a state message as last sent: only those that changed go again.
struct Sent {
    std::map<std::string, std::string> fields;
    void put(std::string& state, const char* key, std::string value) {
        auto& was = fields[key];
        if (was == value) return;
        state += std::string(",\"") + key + "\":" + value;
        was = std::move(value);
    }
    void forget(const char* key) { fields.erase(key); }
};

std::string hello(const std::string& app, const char* role, const std::string& device) {
    std::string one = withShapeHash(device);
    std::replace(one.begin(), one.end(), '\n', ' ');  // a message is a line
    std::replace(one.begin(), one.end(), '\r', ' ');
    return "{\"type\":\"hello\",\"protocol\":1,\"app\":" + quoted(app) + ",\"role\":\"" + role + "\",\"device\":" + one +
           "}\n";
}

}  // namespace

// ---- drum

struct DrumLink::State {
    Sent sent;
    std::vector<std::string> voices;             // each as last sent
    std::vector<std::vector<std::string>> ids;   // each voice's param ids, in order
    std::map<std::string, std::string> params;   // every id the definition has, and its label
    std::map<std::string, std::string> answers;  // what the app's own actions last showed
};

DrumLink::DrumLink(drumpad::DrumHost& host, std::string app, Options options)
    : Link(std::move(app), std::move(options)), m_host(host), m_state(std::make_unique<State>()) {}

DrumLink::~DrumLink() { stop(); }

void DrumLink::triggered(int voice) { m_host.trigger(voice); }
void DrumLink::woken() { m_host.wake(); }

void DrumLink::received(const std::string& message) {
    State& s = *m_state;
    Value m;
    if (!json::parse(message, m)) return;
    const std::string type = word(m, "type");
    const int voices = m_host.voices();
    const int v = whole(m, "voice"), delta = whole(m, "delta", 0), index = whole(m, "index");
    const bool has = v >= 0 && v < voices;
    // The service guesses what an action does: what the app has now goes again.
    const auto again = [&](int voice) {
        if (voice >= 0 && voice < int(s.voices.size())) s.voices[size_t(voice)].clear();
    };
    const auto allAgain = [&] {
        for (auto& voice : s.voices) voice.clear();
    };
    const unsigned can = m_host.features();

    if (type == "nudge") {
        if (!has || !delta || v >= int(s.ids.size())) return;
        const auto& ids = s.ids[size_t(v)];
        const auto at = std::find(ids.begin(), ids.end(), word(m, "param"));
        const int p = int(at - ids.begin());
        if (at != ids.end() && p < m_host.params(v)) m_host.nudge(v, p, delta);
        again(v);
        return;
    }
    if (type != "action") return;
    const std::string a = word(m, "action");
    if (a == "set_step") {
        const int step = whole(m, "step");
        if (has && step >= 0 && step < m_host.steps(v)) m_host.setStep(v, step, truth(m, "on"));
        again(v);
    } else if (a == "play") {
        m_host.setPlaying(truth(m, "on"));
        s.sent.forget("playing");
    } else if (a == "restart") {
        m_host.restart();
    } else if (a == "mute") {
        if (has) m_host.setMuted(v, truth(m, "on"));
        again(v);
    } else if (a == "solo") {
        if (has && (can & drumpad::kOwnSolo)) m_host.toggleSolo(v);
        allAgain();
    } else if (a == "clear_voice") {
        if (has && (can & drumpad::kCanErase)) m_host.clearVoice(v);
        again(v);
    } else if (a == "clear_pattern") {
        if (can & drumpad::kCanClearAll) m_host.clearPattern();
        allAgain();
    } else if (a == "copy_voice") {
        const int from = whole(m, "from"), to = whole(m, "to");
        if ((can & drumpad::kCanCopy) && from >= 0 && from < voices && to >= 0 && to < voices)
            m_host.copyVoice(from, to);
        again(to);
    } else if (a == "set_length") {
        const int steps = whole(m, "steps");
        if (has && (can & drumpad::kCanLength) && steps >= 1 && steps <= 256) m_host.setLength(v, steps);
        again(v);
    } else if (a == "pattern") {
        if ((can & drumpad::kCanPatterns) && index >= 0 && index < m_host.patterns()) m_host.setPattern(index);
        s.sent.forget("pattern");
        allAgain();
    } else if (a == "bank") {
        if (index >= 0 && index < m_host.banks()) m_host.setBank(index);
        s.sent.forget("bank");
        allAgain();
    } else if (a == "swing") {
        if (can & drumpad::kCanSwing) m_host.nudgeSwing(delta);
        s.sent.forget("swing");
    } else if (a == "tempo") {
        if (can & drumpad::kCanTempo) m_host.nudgeTempo(delta);
        s.sent.forget("tempo");
    } else if (a == "level") {
        if (has && (can & drumpad::kCanLevel)) m_host.nudgeLevel(v, delta);
        again(v);
    } else if (a == "next_view") {
        if (can & drumpad::kCanViews) m_host.nextView();
        allAgain();
    } else if (a == "load_kit") {
        if ((can & drumpad::kCanKits) && index >= 0 && index < m_host.kits()) m_host.loadKit(index);
        allAgain();
    } else if (a == "custom") {
        const std::string name = word(m, "name");
        if (m_host.handles(name)) s.answers[name] = m_host.act(name, whole(m, "value", 0));
        s.sent.forget("actions");
        allAgain();
    }
}

void DrumLink::report(bool fresh, std::string& out) {
    State& s = *m_state;
    const int count = std::clamp(m_host.voices(), 0, 64);
    const unsigned can = m_host.features();

    // The voices, and the params they name.
    bool grew = false;
    std::vector<std::string> voices(static_cast<size_t>(count));
    s.ids.assign(size_t(count), {});
    for (int v = 0; v < count; ++v) {
        std::string one = "\"name\":" + quoted(m_host.voiceName(v)) + ",\"steps\":\"";
        const int steps = std::clamp(m_host.steps(v), 0, 256);
        for (int i = 0; i < steps; ++i) one += m_host.step(v, i) ? 'x' : '.';
        one += std::string("\",\"mute\":") + boolean(m_host.muted(v));
        if (can & drumpad::kOwnSolo) one += std::string(",\"solo\":") + boolean(m_host.soloed(v));
        if (can & drumpad::kCanLevel) one += ",\"level\":" + quoted(m_host.nudgeLevel(v, 0));
        auto& ids = s.ids[size_t(v)];
        std::string params;
        const int n = std::clamp(m_host.params(v), 0, 256);
        for (int p = 0; p < n; ++p) {
            const drumpad::Param now = m_host.param(v, p);
            const std::string base = slug(now.name, "p" + std::to_string(p + 1));
            std::string id = base;
            for (int i = 2; std::find(ids.begin(), ids.end(), id) != ids.end(); ++i) id = base + "." + std::to_string(i);
            ids.push_back(id);
            grew = s.params.emplace(id, now.name.empty() ? id : now.name).second || grew;
            params += std::string(p ? "," : "") + "{\"param\":" + quoted(id) + ",\"text\":" + quoted(now.value) + "}";
        }
        one += ",\"params\":[" + params + "]";
        if (can & drumpad::kCanFavourites) {
            std::string favourites;
            for (int slot = 0; slot < 8; ++slot) {
                const int p = m_host.favourite(v, slot);
                favourites += std::string(slot ? "," : "") +
                              quoted(p >= 0 && p < int(ids.size()) ? ids[size_t(p)] : std::string("-"));
            }
            one += ",\"favourites\":[" + favourites + "]";
        }
        voices[size_t(v)] = std::move(one);
    }

    // A param the definition lacks needs a new one, which forgets the state.
    if (grew || fresh) {
        std::string params;
        for (const auto& [id, label] : s.params)
            params += std::string(params.empty() ? "" : ",") + quoted(id) + ":{\"label\":" + quoted(label) +
                      ",\"type\":\"float\",\"domain\":{\"min\":0,\"max\":0}}";
        if (params.empty()) params = "\"none\":{\"label\":\"-\",\"type\":\"float\",\"domain\":{\"min\":0,\"max\":0}}";
        const std::string id = slug(m_app, "app");
        out += hello(m_app, "drum",
                     "{\"artifact_kind\":\"device\",\"schema_version\":\"0.14\",\"device_id\":" + quoted("app/" + id) +
                         ",\"kind\":\"app\",\"identity\":{\"vendor\":" + quoted(m_app) + ",\"name\":" + quoted(m_app) +
                         ",\"protocols\":[\"custom\"]},\"capabilities\":{\"fidelity_tier\":\"full_round_trip\","
                         "\"param_read\":true,\"param_write\":true,\"single_param_edit\":true,\"bulk_load\":false,"
                         "\"bulk_save\":false,\"host_exposable\":false},\"adapters\":{\"opsl_link\":{\"protocol\":"
                         "\"custom\",\"direction\":\"read_write\"}},\"params\":{" + params + "}}");
        s.sent = {};
        s.voices.clear();
    }

    std::string state;
    s.sent.put(state, "title", quoted(m_host.title()));
    static const std::pair<unsigned, const char*> names[] = {
        {drumpad::kCanErase, "erase"},       {drumpad::kCanClearAll, "clear_all"},
        {drumpad::kCanCopy, "copy"},         {drumpad::kCanPatterns, "patterns"},
        {drumpad::kCanLength, "length"},     {drumpad::kCanSwing, "swing"},
        {drumpad::kCanTempo, "tempo"},       {drumpad::kCanLevel, "level"},
        {drumpad::kCanFavourites, "favourites"}, {drumpad::kCanViews, "views"},
        {drumpad::kCanKits, "kits"},         {drumpad::kOwnSolo, "own_solo"}};
    std::string features;
    for (const auto& [bit, name] : names)
        if (can & bit) features += std::string(features.empty() ? "" : ",") + "\"" + name + "\"";
    s.sent.put(state, "features", "[" + features + "]");

    if (s.voices.size() != voices.size() || !s.sent.fields.count("voices")) {
        std::string all;
        for (const std::string& v : voices) all += std::string(all.empty() ? "{" : ",{") + v + "}";
        state += ",\"voices\":[" + all + "]";
        s.sent.fields["voices"] = "sent";
    } else {
        std::string some;
        for (size_t v = 0; v < voices.size(); ++v)
            if (voices[v] != s.voices[v])
                some += std::string(some.empty() ? "" : ",") + "{\"index\":" + std::to_string(v) + "," + voices[v] + "}";
        if (!some.empty()) state += ",\"voice\":[" + some + "]";
    }
    s.voices = std::move(voices);

    s.sent.put(state, "playing", boolean(m_host.playing()));
    std::string head;
    bool one = true;
    for (int v = 0; v < count; ++v) {
        const int at = m_host.playhead(v);
        one = one && at == m_host.playhead(0);
        head += std::string(v ? "," : "") + std::to_string(std::max(at, -1));
    }
    if (count && one) head = std::to_string(std::max(m_host.playhead(0), -1));
    else head = "[" + head + "]";
    s.sent.put(state, "playhead", head);
    s.sent.put(state, "banks", std::to_string(std::clamp(m_host.banks(), 1, 128)));
    s.sent.put(state, "bank", std::to_string(std::clamp(m_host.bank(), 0, 127)));
    if (can & drumpad::kCanPatterns) {
        s.sent.put(state, "patterns", std::to_string(std::clamp(m_host.patterns(), 1, 1024)));
        s.sent.put(state, "pattern", std::to_string(std::clamp(m_host.pattern(), 0, 1023)));
    }
    if (can & drumpad::kCanKits) s.sent.put(state, "kits", std::to_string(std::clamp(m_host.kits(), 0, 1024)));
    if (can & drumpad::kCanSwing) s.sent.put(state, "swing", quoted(m_host.nudgeSwing(0)));
    if (can & drumpad::kCanTempo) s.sent.put(state, "tempo", quoted(m_host.nudgeTempo(0)));
    std::string actions;
    for (const std::string& name : m_options.actions)
        if (m_host.handles(name))
            actions += std::string(actions.empty() ? "" : ",") + quoted(name) + ":" + quoted(s.answers[name]);
    s.sent.put(state, "actions", "{" + actions + "}");

    if (!state.empty()) out += "{\"type\":\"state\"" + state + "}\n";
}

// ---- params

struct ParamLink::State {
    Sent sent;
    std::map<std::string, std::string> values;  // each as last sent
    std::vector<ParamValue> now;
    unsigned revision = 0;
};

ParamLink::ParamLink(ParamHost& host, std::string app, Options options)
    : Link(std::move(app), std::move(options)), m_host(host), m_state(std::make_unique<State>()) {}

ParamLink::~ParamLink() { stop(); }

void ParamLink::woken() { m_host.wake(); }

void ParamLink::received(const std::string& message) {
    State& s = *m_state;
    Value m;
    if (!json::parse(message, m)) return;
    const std::string type = word(m, "type"), param = word(m, "param");
    if (type == "set") {
        const Value* v = m.get("value");
        if (!v || param.empty()) return;
        if (v->type == Value::String) m_host.set(param, Scalar::of(v->text));
        else if (v->type == Value::Number) m_host.set(param, Scalar::of(v->number));
        else if (v->type == Value::Bool) m_host.set(param, {Scalar::kBool, v->number, {}});
        s.values.erase(param);  // the app's word goes back, whatever it is
    } else if (type == "nudge") {
        if (const int delta = whole(m, "delta", 0); delta && !param.empty()) m_host.nudge(param, delta);
        s.values.erase(param);
    } else if (type == "action") {
        const std::string a = word(m, "action");
        if (a == "press") {
            const int page = whole(m, "page"), pad = whole(m, "pad");
            if (page >= 0 && page < m_host.padPages() && pad >= 0 && pad < 16) m_host.press(page, pad);
        } else if (a == "next_bank") {
            m_host.nextBank();
        }
    }
}

void ParamLink::report(bool fresh, std::string& out) {
    State& s = *m_state;
    const unsigned revision = m_host.revision();
    if (fresh || revision != s.revision) {
        s.revision = revision;
        out += hello(m_app, "synth", m_host.device());
        s.sent = {};
        s.values.clear();
    }

    std::string state;
    if (const std::string title = m_host.title(); !title.empty()) s.sent.put(state, "title", quoted(title));
    s.sent.put(state, "banks", std::to_string(std::clamp(m_host.banks(), 1, 128)));
    std::string pages;
    const int count = std::clamp(m_host.padPages(), 0, 32);
    for (int page = 0; page < count; ++page) {
        std::string pads;
        for (int i = 0; i < 16; ++i) {
            const launchkey::Pad pad = m_host.pad(page, i);
            const auto channel = [](uint8_t c) { return std::to_string(std::min<int>(c, 127)); };
            pads += std::string(i ? "," : "") + "{\"label\":" + quoted(pad.label) + ",\"colour\":[" +
                    channel(pad.colour.r) + "," + channel(pad.colour.g) + "," + channel(pad.colour.b) +
                    "],\"lit\":" + boolean(pad.lit) + ",\"selected\":" + boolean(pad.selected) + "}";
        }
        pages += std::string(page ? "," : "") + "[" + pads + "]";
    }
    s.sent.put(state, "pads", "[" + pages + "]");

    s.now.clear();
    m_host.values(s.now);
    std::string values;
    for (const ParamValue& p : s.now) {
        const Scalar& v = p.value;
        std::string one = v.kind == Scalar::kText ? quoted(v.text)
                          : v.kind == Scalar::kBool ? std::string(boolean(v.number != 0))
                                                    : number(v.number);
        if (!p.text.empty()) one = "{\"value\":" + one + ",\"text\":" + quoted(p.text) + "}";
        auto& was = s.values[p.param];
        if (was == one) continue;
        values += std::string(values.empty() ? "" : ",") + quoted(p.param) + ":" + one;
        was = std::move(one);
    }
    if (!values.empty()) state += ",\"values\":{" + values + "}";

    if (!state.empty()) out += "{\"type\":\"state\"" + state + "}\n";
}

// ---- synth: its knob pages as params "k<page>.<knob>"

struct SynthLink::Knobs : ParamHost {
    launchkey::SynthHost& host;
    std::string m_app, shape;  // the names the definition was made from
    unsigned m_revision = 0;

    Knobs(launchkey::SynthHost& h, std::string app) : host(h), m_app(std::move(app)) {}

    int count() { return std::clamp(host.pages(), 0, 64); }
    static std::string id(int page, int knob) { return "k" + std::to_string(page) + "." + std::to_string(knob); }

    std::string names() {
        std::string out;
        for (int page = 0; page < count(); ++page) {
            out += host.pageName(page) + '\n';
            for (int k = 0; k < 8; ++k) out += host.knob(page, k).name + '\n';
        }
        return out;
    }
    std::string title() override { return host.title(); }
    unsigned revision() override {
        if (const std::string now = names(); now != shape) {
            shape = now;
            ++m_revision;
        }
        return m_revision;
    }
    std::string device() override {
        std::string params, pages;
        for (int page = 0; page < count(); ++page) {
            std::string slots;
            for (int k = 0; k < 8; ++k) {
                const launchkey::Knob knob = host.knob(page, k);
                slots += k ? "," : "";
                if (knob.name.empty()) {
                    slots += "null";
                    continue;
                }
                slots += "{\"param\":" + quoted(id(page, k)) + "}";
                params += std::string(params.empty() ? "" : ",") + quoted(id(page, k)) + ":{\"label\":" +
                          quoted(knob.name) + ",\"type\":\"float\",\"domain\":{\"min\":0,\"max\":0}}";
            }
            const std::string name = host.pageName(page);
            pages += std::string(page ? "," : "") + "{\"id\":\"" + std::to_string(page) + "\",\"name\":" +
                     quoted(name.empty() ? "PAGE " + std::to_string(page + 1) : name) + ",\"slots\":[" + slots + "]}";
        }
        if (params.empty()) params = "\"none\":{\"label\":\"-\",\"type\":\"float\",\"domain\":{\"min\":0,\"max\":0}}";
        return "{\"artifact_kind\":\"device\",\"schema_version\":\"0.14\",\"device_id\":" +
               quoted("app/" + slug(m_app, "app")) + ",\"kind\":\"app\",\"identity\":{\"vendor\":" + quoted(m_app) +
               ",\"name\":" + quoted(m_app) +
               ",\"protocols\":[\"custom\"]},\"capabilities\":{\"fidelity_tier\":\"full_round_trip\",\"param_read\":"
               "true,\"param_write\":true,\"single_param_edit\":true,\"bulk_load\":false,\"bulk_save\":false,"
               "\"host_exposable\":false},\"adapters\":{\"opsl_link\":{\"protocol\":\"custom\",\"direction\":"
               "\"read_write\"}},\"params\":{" + params + "}" + (pages.empty() ? "" : ",\"pages\":[" + pages + "]") + "}";
    }
    void values(std::vector<ParamValue>& out) override {
        for (int page = 0; page < count(); ++page)
            for (int k = 0; k < 8; ++k) {
                launchkey::Knob knob = host.knob(page, k);
                if (!knob.name.empty()) out.push_back({id(page, k), Scalar::of(std::move(knob.value)), {}});
            }
    }
    void set(const std::string&, const Scalar&) override {}  // no domain: the service only nudges
    void nudge(const std::string& param, int delta) override {
        for (int page = 0; page < count(); ++page)
            for (int k = 0; k < 8; ++k)
                if (param == id(page, k)) host.nudge(page, k, delta);
    }
    int padPages() override { return host.padPages(); }
    launchkey::Pad pad(int page, int i) override { return host.pad(page, i); }
    void press(int page, int i) override { host.press(page, i); }
    int banks() override { return host.banks(); }
    void nextBank() override { host.nextBank(); }
    void wake() override { host.wake(); }
};

SynthLink::SynthLink(launchkey::SynthHost& host, std::string app, Options options)
    : m_knobs(std::make_unique<Knobs>(host, app)),
      m_link(std::make_unique<ParamLink>(*m_knobs, std::move(app), std::move(options))) {}

SynthLink::~SynthLink() = default;

}  // namespace opsl::link
