
#ifndef FILEINFO_H
#define FILEINFO_H

#include <filesystem>
#include <cstdint>
#include <cstddef>

struct FileInfo {
    std::filesystem::path name;
    std::filesystem::path fullPath;
    std::filesystem::path extension;
    std::uintmax_t size;
};

struct CategoryStats {
    std::size_t count = 0;
    std::uintmax_t totalSize = 0;
};

#endif
