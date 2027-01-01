#include "ol_loader/game_data_folder.hpp"

#include <cerrno>
#include <cstdint>
#include <iterator>

#include <dlfcn.h>
#include <sys/param.h>

#include <sys/mount.h>
#include <sys/uio.h>
#include <unistd.h>

#include "ol_loader/log.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

namespace {

/* Only one of the system's libraries has these, and it may not be there. */
template <typename Function> Function *findSystemFunction(const char *name) {
    if (const uint64_t here = Process(getpid()).systemFunction(name)) {
        return reinterpret_cast<Function *>(here);
    }
    void *const library = dlopen("libkernel_sys.sprx", RTLD_LAZY);
    return reinterpret_cast<Function *>(library ? dlsym(library, name) : nullptr);
}

iovec partOf(const char *text) {
    return {.iov_base = const_cast<char *>(text), .iov_len = __builtin_strlen(text) + 1};
}

class SystemMounts : public Mounts {
  public:
    bool add(const std::string &folder, const std::string &place) override {
        using Mount = int(iovec * parts, unsigned int count, int flags);
        auto *const mount = findSystemFunction<Mount>("nmount");
        if (!mount || !findSystemFunction<Unmount>("unmount")) {
            log("data folder: the function for it was not found");
            return false;
        }
        char problem[256] = {};
        iovec parts[] = {
            partOf("fstype"), partOf("nullfs"),
            partOf("fspath"), partOf(place.c_str()),
            partOf("from"),   partOf(folder.c_str()),
            partOf("errmsg"), {.iov_base = problem, .iov_len = sizeof problem},
        };
        if (mount(parts, static_cast<unsigned int>(std::size(parts)), static_cast<int>(MNT_RDONLY)) != 0) {
            const int error = errno;
            problem[sizeof problem - 1] = '\0';
            log("data folder: error ", error, " ", static_cast<const char *>(problem));
            return false;
        }
        return true;
    }

    /* Never by force: nobody knows what this console does then. */
    bool remove(const std::string &place) override {
        auto *const unmount = findSystemFunction<Unmount>("unmount");
        return unmount && unmount(place.c_str(), 0) == 0;
    }

    bool isReadOnly(const std::string &place) override { return access(place.c_str(), W_OK) != 0 && errno == EROFS; }

  private:
    using Unmount = int(const char *place, int flags);
};

} // namespace

std::unique_ptr<Mounts> systemMounts() {
    return std::make_unique<SystemMounts>();
}

} // namespace ol::loader
