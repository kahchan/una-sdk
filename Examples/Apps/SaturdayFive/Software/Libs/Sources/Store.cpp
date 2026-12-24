#include "Store.hpp"

namespace Five {

namespace {
struct Temp {
    char s[40];
    explicit Temp(const char *path) { std::snprintf(s, sizeof s, "%s.new", path); }
};

bool readFrom(const SDK::Kernel &kernel, const char *path, void *data, size_t size)
{
    auto f = kernel.fs.file(path);
    if (!f || !f->open()) {
        return false;
    }
    size_t n = 0;
    const bool ok = f->size() >= size && f->read(static_cast<char *>(data), size, n) && n == size;
    f->close();
    return ok;
}
}

bool readFile(const SDK::Kernel &kernel, const char *path, void *data, size_t size)
{
    // The second name is there only if the watch stopped between the remove and the rename below.
    return readFrom(kernel, path, data, size) || (!kernel.fs.exist(path) && readFrom(kernel, Temp(path).s, data, size));
}

bool writeFile(const SDK::Kernel &kernel, const char *path, const void *data, size_t size)
{
    if (!kernel.fs.mkdir(kDir) && !kernel.fs.exist(kDir)) {
        return false;
    }
    const Temp temp(path);
    auto f = kernel.fs.file(temp.s);
    if (!f || !f->open(true, true)) {
        return false;
    }
    size_t n = 0;
    const bool written = f->write(static_cast<const char *>(data), size, n) && n == size && f->flush();
    if (!f->close() || !written) {
        kernel.fs.remove(temp.s);
        return false;
    }
    return (!kernel.fs.exist(path) || kernel.fs.remove(path)) && kernel.fs.rename(temp.s, path);
}

} // namespace Five
