#pragma once

#include <fcntl.h>
#include <unistd.h>

namespace browser {

/** \brief Mark every fd above stderr close-on-exec.
 *
 *  Chrome is spawned through `scripts/chrome-xvfb`, which `exec`s `xvfb-run`:
 *  without this the Xvfb it double-forks inherits the crow listen socket and
 *  keeps :8090 busy, so the replacement daemon cannot bind after
 *  `/admin/restart`. CLOEXEC only bites at exec, so the daemon keeps its own
 *  descriptors; the launcher's own pipes are created after this call and
 *  `dup2` onto 1/2 clears the flag anyway.
 */
inline void cloexec_all() {
    // ponytail: 1024 covers any daemon fd; switch to a /proc/self/fd walk if
    // something ever opens higher.
    for (int fd = 3; fd < 1024; ++fd) {
        if (const int flags = ::fcntl(fd, F_GETFD); flags != -1) {
            ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
        }
    }
}

} // namespace browser
