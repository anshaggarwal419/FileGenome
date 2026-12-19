
#ifndef DUPLICATEFINDER_H
#define DUPLICATEFINDER_H

#include "FileInfo.h"
#include <string>
#include <vector>

struct DuplicateGroup {

    std::string hash;

    std::uintmax_t fileSize;

    std::vector<std::size_t> fileIndices;
};

// Complete duplicate detection report
struct DuplicateReport {

    std::vector<DuplicateGroup> groups;

    std::size_t filesHashed = 0;

    std::size_t filesSkippedBySize = 0;

    std::size_t hashFailures = 0;

    std::size_t aliasesSkipped = 0;

    std::size_t identityFailures = 0;

    std::size_t verificationComparisons = 0;

    std::size_t verificationFailures = 0;
};

DuplicateReport findDuplicateFiles(
    const std::vector<FileInfo> &files
);

#endif
