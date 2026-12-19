
#ifndef ANALYZER_H
#define ANALYZER_H

#include "FileInfo.h"

#include <vector>
#include <string>
#include <unordered_map>

std::string getCategory(
    std::string extension
);

std::unordered_map<std::string, CategoryStats>
getCategoryStats(const std::vector<FileInfo> &files);

std::vector<std::size_t> getTopKFiles(
    const std::vector<FileInfo> &files,
    std::size_t k
);

std::uintmax_t getTotalSize(
    const std::vector<FileInfo> &files
);

#endif
