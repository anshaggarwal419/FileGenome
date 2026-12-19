
#ifndef IMAGEANALYZER_H
#define IMAGEANALYZER_H

#include "FileInfo.h"
#include <vector>
#include <cstdint>
#include <cstddef>

// Store image perceptual hash
struct ImageSignature {

    std::size_t fileIndex;

    std::uint64_t hash;
};

// Store a similar image pair
struct SimilarImagePair {

    std::size_t firstIndex;

    std::size_t secondIndex;

    unsigned int distance;
};

// Store complete image analysis report
struct ImageReport {

    std::vector<SimilarImagePair> pairs;

    std::size_t imagesHashed = 0;

    std::size_t imagesSkipped = 0;

    std::size_t comparisons = 0;

    std::size_t totalMatches = 0;
};

ImageReport findSimilarImages(
    const std::vector<FileInfo> &files,
    unsigned int threshold = 6
);

#endif
