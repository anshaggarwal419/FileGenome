
#ifndef DATABASE_H
#define DATABASE_H

#include "FileInfo.h"
#include "DuplicateFinder.h"
#include "ImageAnalyzer.h"
#include "RelationshipGraph.h"

#include <filesystem>
#include <vector>
#include <cstdint>

// Performance and storage metrics
struct ScanMetrics {

    double scanTime = 0;

    double duplicateTime = 0;

    double imageTime = 0;

    double graphTime = 0;

    std::uintmax_t redundantBytes = 0;
};

// Store a complete scan in SQLite
std::int64_t saveScan(
    const std::filesystem::path &databasePath,
    const std::filesystem::path &rootPath,
    const std::vector<FileInfo> &files,
    const DuplicateReport &duplicates,
    const ImageReport &images,
    const GraphReport &graph,
    const ScanMetrics &metrics
);

#endif
