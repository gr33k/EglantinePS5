#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "headless/held_nup_fd.hpp"
static bool synthetic_file_device = false;
static bool synthetic_root_lstat = false;
static bool replace_root = false;
static std::string root_to_replace, displaced_root, replacement_root;
extern "C" int __real_fstat(int, struct stat*);
extern "C" int __real_lstat(const char*, struct stat*);
extern "C" int __wrap_lstat(const char* path, struct stat* st) {
    const int rc = __real_lstat(path, st);
    if (rc == 0 && synthetic_root_lstat && S_ISDIR(st->st_mode))
        st->st_ino = static_cast<ino_t>(st->st_ino + 1);
    return rc;
}
extern "C" int __wrap_fstat(int fd, struct stat* st) {
    const int rc = __real_fstat(fd, st);
    if (rc == 0 && synthetic_file_device && S_ISREG(st->st_mode))
        st->st_dev = static_cast<dev_t>(st->st_dev + 1);
    return rc;
}
extern "C" int __wrap_openat(int, const char*, int, ...) {
    if (replace_root) {
        replace_root = false;
        if (rename(root_to_replace.c_str(), displaced_root.c_str()) != 0 ||
            rename(replacement_root.c_str(), root_to_replace.c_str()) != 0)
            std::abort();
    }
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
    // PS5 can report a mounted file device differing from its held root.
    // The fallback still pins the same root and checks the leaf with O_NOFOLLOW.
    synthetic_file_device = true;
    held = emuhub_direct_nup::HeldNupFd::OpenAt(real, root, 1024, &error);
    synthetic_file_device = false;
    if (!held) { std::fprintf(stderr,"different file device rejected: %s\n",error.c_str()); return 8; }
    held.reset();
    // PS5 can expose a synthetic root inode through lstat(path) even
    // though two opened directory handles identify the same root.
    synthetic_root_lstat = true;
    held = emuhub_direct_nup::HeldNupFd::OpenAt(real, root, 1024, &error);
    synthetic_root_lstat = false;
    if (!held) { std::fprintf(stderr,"synthetic root lstat rejected: %s\n",error.c_str()); return 13; }
    held.reset();
    const std::string link = root + "/b.nup";
    if (symlink(real.c_str(), link.c_str())) return 6;
    auto denied = emuhub_direct_nup::HeldNupFd::OpenAt(link, root, 1024, &error);
    if (denied) return 7;
    unlink(link.c_str());

    // A replaced root must not let direct open adopt the replacement's file.
    root_to_replace = root;
    displaced_root = std::string(base) + "/old-roms";
    replacement_root = std::string(base) + "/new-roms";
    if (mkdir(replacement_root.c_str(), 0700)) return 9;
    const std::string replacement_file = replacement_root + "/a.nup";
    fd = open(replacement_file.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0 || write(fd, bytes, sizeof bytes) != sizeof bytes) return 10;
    close(fd);
    replace_root = true;
    denied = emuhub_direct_nup::HeldNupFd::OpenAt(real, root, 1024, &error);
    if (denied || error.find("identity=1") == std::string::npos) return 11;
    if (rename(root.c_str(), replacement_root.c_str()) ||
        rename(displaced_root.c_str(), root.c_str())) return 12;
    unlink(replacement_file.c_str());
    unlink(real.c_str());
    rmdir(replacement_root.c_str()); rmdir(root.c_str()); rmdir(base);
    std::puts("PASS direct fallback, different file device, symlink denial and root replacement");
}
