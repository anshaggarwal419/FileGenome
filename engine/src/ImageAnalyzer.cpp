#include "ImageAnalyzer.h"
#include "Analyzer.h"
#include "BKTree.h"
#include "Parallel.h"
#include "FingerprintCache.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <optional>
#include <cstdint>
#include <algorithm>

using namespace std;
namespace fs = std::filesystem;


// Generate a 64-bit difference hash without caching

static optional<uint64_t> calculateDHashUncached(
    const fs::path& path
) {

    try {

        error_code ec;

        uintmax_t fileSize =
            fs::file_size(path, ec);

        const uintmax_t MAX_IMAGE_SIZE =
            64ULL * 1024 * 1024;

        if (ec ||
            fileSize == 0 ||
            fileSize > MAX_IMAGE_SIZE) {

            return nullopt;
        }


        // Read encoded image bytes

        ifstream file(path, ios::binary);

        if (!file.is_open())
            return nullopt;

        vector<unsigned char> buffer(
            static_cast<size_t>(fileSize)
        );

        file.read(
            reinterpret_cast<char*>(buffer.data()),
            static_cast<streamsize>(buffer.size())
        );

        if (file.bad() ||
            file.gcount() !=
                static_cast<streamsize>(buffer.size())) {

            return nullopt;
        }

        int extra = file.peek();

        if (file.bad() ||
            !file.eof() ||
            extra != ifstream::traits_type::eof()) {

            return nullopt;
        }


        // Decode image as grayscale

        cv::Mat image = cv::imdecode(
            buffer,
            cv::IMREAD_GRAYSCALE
        );

        if (image.empty())
            return nullopt;


        // Resize to 9 columns and 8 rows

        cv::Mat resized;

        cv::resize(
            image,
            resized,
            cv::Size(9, 8),
            0,
            0,
            cv::INTER_AREA
        );


        // Generate 64-bit difference hash

        uint64_t hash = 0;

        for (int row = 0; row < 8; row++) {

            for (int col = 0; col < 8; col++) {

                unsigned char left =
                    resized.at<unsigned char>(
                        row, col
                    );

                unsigned char right =
                    resized.at<unsigned char>(
                        row, col + 1
                    );

                hash <<= 1;

                if (left > right) {

                    hash |= 1ULL;
                }
            }
        }

        return hash;
    }

    catch (const std::exception&) {

        return nullopt;
    }
}


// Generate dHash using persistent cache

static optional<uint64_t> calculateDHash(
    const fs::path& path
) {

    return FingerprintCache::instance().cachedDHash(
        path,
        [&]() {

            return calculateDHashUncached(path);
        }
    );
}


// Calculate Hamming distance

static unsigned int calculateHammingDistance(
    uint64_t first,
    uint64_t second
) {

    uint64_t difference = first ^ second;

    unsigned int distance = 0;

    while (difference != 0) {

        difference &= difference - 1;

        distance++;
    }

    return distance;
}


// BK-Tree compatibility helpers
// Support versions that accept a comparison counter.

template<typename Tree>

static auto searchTree(
    Tree& tree,
    uint64_t hash,
    unsigned int threshold,
    size_t& comparisons,
    int
) -> decltype(
    tree.search(hash, threshold, comparisons)
) {

    return tree.search(
        hash,
        threshold,
        comparisons
    );
}


template<typename Tree>

static auto searchTree(
    Tree& tree,
    uint64_t hash,
    unsigned int threshold,
    size_t& comparisons,
    long
) -> decltype(
    tree.search(hash, threshold)
) {

    return tree.search(hash, threshold);
}


template<typename Tree>

static auto insertIntoTree(
    Tree& tree,
    uint64_t hash,
    size_t fileIndex,
    size_t& comparisons,
    int
) -> decltype(
    tree.insert(hash, fileIndex, comparisons),
    void()
) {

    tree.insert(
        hash,
        fileIndex,
        comparisons
    );
}


template<typename Tree>

static auto insertIntoTree(
    Tree& tree,
    uint64_t hash,
    size_t fileIndex,
    size_t& comparisons,
    long
) -> decltype(
    tree.insert(hash, fileIndex),
    void()
) {

    tree.insert(hash, fileIndex);
}


// Extract the file index from a BK-Tree match

template<typename Match>

static auto getMatchIndex(
    const Match& match,
    int
) -> decltype(
    static_cast<size_t>(match.fileIndex)
) {

    return static_cast<size_t>(match.fileIndex);
}


template<typename Match>

static auto getMatchIndex(
    const Match& match,
    long
) -> decltype(
    static_cast<size_t>(match.first)
) {

    return static_cast<size_t>(match.first);
}


template<typename Match>

static auto getMatchIndex(
    const Match& match,
    ...
) -> decltype(
    static_cast<size_t>(match.index)
) {

    return static_cast<size_t>(match.index);
}


static size_t getMatchIndex(
    size_t index,
    int
) {

    return index;
}


// Main similar image detection algorithm

ImageReport findSimilarImages(
    const vector<FileInfo>& files,
    unsigned int threshold
) {

    ImageReport report;

    threshold = min(threshold, 64U);

    vector<size_t> imageIndices;


    // Step 1: Identify image files

    for (size_t i = 0; i < files.size(); i++) {

        string category = getCategory(
            files[i].extension.u8string()
        );

        if (category == "Images") {

            imageIndices.push_back(i);
        }
    }

    if (imageIndices.empty())
        return report;


    // Step 2: Allocate image hash storage

    vector<optional<uint64_t>> hashes(
        files.size()
    );


    // Prevent excessive internal OpenCV threading

    cv::setNumThreads(1);


    // Step 3: Parallel perceptual hashing

    size_t workerCount = parallelFor(
        imageIndices.size(),
        [&](size_t taskIndex) {

            size_t fileIndex =
                imageIndices[taskIndex];

            hashes[fileIndex] = calculateDHash(
                files[fileIndex].fullPath
            );
        }
    );

    cout << "\nImage analysis workers: "
         << workerCount << endl;


    // Step 4: Create a BK-Tree

    BKTree tree;

    const size_t MAX_STORED_PAIRS = 1000;


    // Step 5: Search for similar images

    for (size_t fileIndex : imageIndices) {

        if (!hashes[fileIndex]) {

            report.imagesSkipped++;

            continue;
        }

        report.imagesHashed++;

        uint64_t currentHash =
            *hashes[fileIndex];


        // Search previously processed images

        const auto matches = searchTree(
            tree,
            currentHash,
            threshold,
            report.comparisons,
            0
        );


        // Process matching images

        for (const auto& match : matches) {

            size_t previousIndex =
                getMatchIndex(match, 0);

            if (previousIndex >= files.size() ||
                previousIndex == fileIndex ||
                !hashes[previousIndex]) {

                continue;
            }

            unsigned int distance =
                calculateHammingDistance(
                    currentHash,
                    *hashes[previousIndex]
                );

            if (distance > threshold)
                continue;

            report.totalMatches++;


            // Limit stored pairs to prevent
            // excessive memory consumption

            if (report.pairs.size() <
                MAX_STORED_PAIRS) {

                SimilarImagePair pair;

                pair.firstIndex = previousIndex;

                pair.secondIndex = fileIndex;

                pair.distance = distance;

                report.pairs.push_back(pair);
            }
        }


        // Insert current image after searching
        // to avoid comparison with itself

        insertIntoTree(
            tree,
            currentHash,
            fileIndex,
            report.comparisons,
            0
        );
    }

    return report;
}