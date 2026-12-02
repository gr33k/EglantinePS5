#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "headless/held_nup_fd.hpp"
extern "C" int __wrap_openat(int, const char*, int, ...) {
    errno = EPERM;
    return -1;
}
int main() {
    char templ[] = "/tmp/eh-nup-open-XXXXXX";
    char *base = mkdtemp(templ);
    if (!base) return 1;
    const std::string root = std::string(base) + "/roms";
    if (mkdir(root.c_str(), 0700)) return 2;
    const std::string real = root + "/a.nup";
    int fd = open(real.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return 3;
    const char bytes[128] = {'N','U','P',1};
    if (write(fd, bytes, sizeof bytes) != sizeof bytes) return 4;
    close(fd);
    std::string error;
    auto held = emuhub_direct_nup::HeldNupFd::OpenAt(real, root, 1024, &error);
    if (!held) { std::fprintf(stderr,"direct fallback failed: %s\n",error.c_str()); return 5; }
    held.reset();
    const std::string link = root + "/b.nup";
    if (symlink(real.c_str(), link.c_str())) return 6;
    auto denied = emuhub_direct_nup::HeldNupFd::OpenAt(link, root, 1024, &error);
    if (denied) return 7;
    unlink(link.c_str()); unlink(real.c_str()); rmdir(root.c_str()); rmdir(base);
    std::puts("PASS direct fallback and symlink denial");
}
