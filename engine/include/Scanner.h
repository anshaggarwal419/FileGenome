
#ifndef SCANNER_H
#define SCANNER_H

#include "FileInfo.h"
#include <vector>
#include <filesystem>

std::vector<FileInfo> scanDirectory(
    const std::filesystem::path &folderPath
);

#endif
