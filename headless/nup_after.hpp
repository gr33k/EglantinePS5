#pragma once
#include "emuhub_direct_nup.hpp"
#include <array>
#include <cerrno>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

// Provider evidence only. No write access to the game, ticket or saves.
namespace nup_after {
using Stat = struct stat;
inline constexpr char root[] = "/data/homebrew/PPSA91337/content/switch2";
inline constexpr char config[] = "/data/homebrew/PPSA91337/config";
inline constexpr char arm[] = "/data/homebrew/PPSA91337/config/nup-after-arm-v1.txt";
inline bool object(const Stat& a, const Stat& b) {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_mode == b.st_mode;
}
inline bool same(const Stat& a, const Stat& b) {
    return object(a,b) && a.st_size == b.st_size && a.st_nlink == b.st_nlink &&
        a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec &&
        a.st_ctim.tv_sec == b.st_ctim.tv_sec && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
}
inline bool regular(const Stat& s) { return S_ISREG(s.st_mode) && s.st_nlink <= 1; }
struct FD {
    int fd = -1;
    FD() = default;
    FD(const FD&) = delete;
    ~FD() { if (fd >= 0) ::close(fd); }
    bool stat(Stat& s) const { return fd >= 0 && !::fstat(fd,&s); }
    bool read(const char* path, Stat& s) {
        fd = ::open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
        return stat(s) && regular(s);
    }
    bool create(const char* path) {
        fd = ::open(path,O_CREAT|O_EXCL|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
        return fd >= 0;
    }
};
inline bool exact(const FD& f, const std::string& body) {
    char buf[512];
    return body.size() < sizeof buf && ::pread(f.fd,buf,sizeof buf,0) == (ssize_t)body.size() &&
        std::string_view(buf,body.size()) == body;
}
inline bool uuid(std::string_view s) {
    if (s.size()!=36 || s=="00000000-0000-0000-0000-000000000000") return false;
    for (unsigned i=0;i<36;++i) {
        const char c=s[i];
        if (i==8 || i==13 || i==18 || i==23) { if (c!='-') return false; }
        else if (!(c>='0' && c<='9') && !(c>='a' && c<='f')) return false;
    }
    return true;
}
struct Proof {
    std::string path, body, receipt, used;
    FD ticket, claim, output;
    Stat media{}, request{}, marker{}, made{};
    std::array<Stat,6> dirs{};
    bool armed=false, played=false, stopped=false, eligible=false, issued=false;
    bool directories(bool initial) {
        const char* paths[]={"/data","/data/homebrew","/data/homebrew/PPSA91337",
            "/data/homebrew/PPSA91337/content",root,config};
        for (unsigned i=0;i<dirs.size();++i) {
            FD dir;
            dir.fd=::open(paths[i],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
            Stat s{};
            if (!dir.stat(s) || !S_ISDIR(s.st_mode)) return false;
            if (initial) dirs[i]=s;
            else if (!object(dirs[i],s) || (i==4 && !same(dirs[i],s))) return false;
        }
        return true;
    }
    bool current(int game) {
        Stat s{};
        FD fresh, file, check;
        return directories(false) && !::fstat(game,&s) && same(media,s) &&
            file.read(path.c_str(),s) && same(media,s) &&
            ticket.stat(s) && same(request,s) && exact(ticket,body) &&
            fresh.read(arm,s) && same(request,s) && exact(fresh,body) &&
            claim.stat(s) && same(marker,s) && check.read(used.c_str(),s) && same(marker,s);
    }
    void capture(int argc, char** argv, const std::string& rom, int game, const Stat& opened) noexcept {
        try {
            if (!argv || !emuhub_direct_nup::under(rom,root) || rom.size()<=sizeof(root)+4) return;
            std::string_view id;
            bool seen=false;
            for (int i=0;i<argc;++i) {
                if (!argv[i]) return;
                std::string_view a(argv[i]);
                if (a=="--rom") {
                    if (seen || ++i>=argc || !argv[i] || rom!=argv[i]) return;
                    seen=true;
                } else if (a=="--nup-after") {
                    if (!id.empty() || ++i>=argc || !argv[i] || !uuid(argv[i])) return;
                    id=argv[i];
                } else if (a.starts_with("--rom=") || a.starts_with("--nup-after=")) return;
            }
            if (!seen || id.empty() || !directories(true) || ::fstat(game,&media) ||
                !regular(media) || !same(media,opened) || media.st_size<=0 ||
                media.st_dev!=dirs[4].st_dev || !ticket.read(arm,request) ||
                request.st_dev!=dirs[5].st_dev) return;
            const auto now=::time(nullptr);
            if (now<=0 || request.st_mtime>now || request.st_mtime<now-120) return;
            path=rom;
            body=std::string(id)+"\n"+rom+"\n"+std::to_string(media.st_size)+"\n";
            if (!exact(ticket,body)) return;
            const auto prefix=std::string(config)+"/nup-after-"+std::string(id);
            receipt=prefix+".ok";
            used=prefix+".used";
            Stat s{};
            if (::lstat(receipt.c_str(),&s)==0 || errno!=ENOENT || !claim.create(used.c_str()) ||
                !claim.stat(marker) || !regular(marker) || marker.st_dev!=request.st_dev ||
                ::fsync(claim.fd)) return;
            armed=current(game);
        } catch (...) { armed=false; }
    }
    void confirm(bool user, unsigned before, unsigned after) {
        played=armed && user && after>before && after-before>=2;
    }
    void shutdown(bool clean) { stopped=played && clean; }
    void finish(bool normal) { eligible=stopped && normal; }
    void revoke() {
        Stat s{};
        FD named;
        if (issued && directoriesForRevoke() && named.read(receipt.c_str(),s) && object(made,s))
            (void)::unlink(receipt.c_str());
        issued=false;
    }
    bool directoriesForRevoke() {
        FD dir;
        dir.fd=::open(config,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        Stat s{};
        return dir.stat(s) && object(dirs[5],s);
    }
    void publish(int game) {
        if (!eligible) return;
        eligible=false;
        if (!current(game) || !output.create(receipt.c_str()) || !output.stat(made)) return;
        issued=true;
        Stat s{};
        FD fresh;
        if (!regular(made) || made.st_dev!=request.st_dev ||
            ::write(output.fd,body.data(),body.size())!=(ssize_t)body.size() ||
            ::fsync(output.fd) || !current(game) || !fresh.read(receipt.c_str(),s) ||
            !object(made,s) || !exact(fresh,body)) revoke();
    }
};
}
