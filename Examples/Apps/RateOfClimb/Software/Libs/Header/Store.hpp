#ifndef STORE_HPP
#define STORE_HPP

#include "SDK/Kernel/Kernel.hpp"

#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "Log.hpp"

// The service writes the log; the GUI only reads it, after a snapshot says that it changed.
namespace Roc {

constexpr const char *kDir = "Data", *kLogPath = "Data/log.bin";

bool readFile(const SDK::Kernel &kernel, const char *path, void *data, size_t size);
bool writeFile(const SDK::Kernel &kernel, const char *path, const void *data, size_t size);

// A file that is missing, cut short or from another version leaves `out` alone.
template <typename T> bool load(const SDK::Kernel &kernel, const char *path, T &out)
{
    static_assert(std::is_trivially_copyable_v<T>);
    uint32_t magic = 0;
    return readFile(kernel, path, &magic, sizeof magic) && magic == T::kMagic && readFile(kernel, path, &out, sizeof out);
}
template <typename T> bool save(const SDK::Kernel &kernel, const char *path, const T &data)
{
    static_assert(std::is_trivially_copyable_v<T>);
    return writeFile(kernel, path, &data, sizeof data);
}

} // namespace Roc

#endif // STORE_HPP
