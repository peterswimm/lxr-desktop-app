// Where the service listens, and who may be at the other end: what the service
// (../opsld) and its client (opsl_link.cpp) must agree on.
// SPDX-License-Identifier: Unlicense
#pragma once

#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <string>

namespace opsl::service {

// $OPSL_SOCKET; else opsl/opsld.sock under $XDG_RUNTIME_DIR, under the user's
// temporary directory on macOS, or in /tmp/opsl-<uid>.
inline std::string socketPath() {
    if (const char* set = std::getenv("OPSL_SOCKET"); set && *set) return set;
    if (const char* run = std::getenv("XDG_RUNTIME_DIR"); run && *run) return std::string(run) + "/opsl/opsld.sock";
#ifdef __APPLE__
    // The same for every process of the user, whatever its TMPDIR.
    char dir[1024];
    const size_t n = ::confstr(_CS_DARWIN_USER_TEMP_DIR, dir, sizeof dir);
    if (n > 1 && n <= sizeof dir) {
        std::string out = dir;
        if (out.back() != '/') out += '/';
        return out + "opsl/opsld.sock";
    }
#endif
    return "/tmp/opsl-" + std::to_string(::geteuid()) + "/opsld.sock";
}

// The other end of a Unix socket is one of this user's own processes.
inline bool sameUser(int fd) {
#ifdef __APPLE__
    uid_t uid = 0;
    gid_t gid = 0;
    return ::getpeereid(fd, &uid, &gid) == 0 && uid == ::geteuid();
#else
    ucred peer{};
    socklen_t size = sizeof peer;
    return ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) == 0 && peer.uid == ::geteuid();
#endif
}

}  // namespace opsl::service
