#include "DuplicateFinder.h"
#include "Parallel.h"
#include "FingerprintCache.h"

#include <openssl/evp.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_map>
#include <vector>
#include <string>
#include <array>
#include <algorithm>
#include <memory>
#include <cstring>

using namespace std;
namespace fs = std::filesystem;


// Calculate SHA-256 without caching

static string calculateSHA256Uncached(
    const fs::path& path,
    uintmax_t expectedSize
) {

    error_code ec;

    if (fs::file_size(path, ec) != expectedSize || ec)
        return "";

    ifstream file(path, ios::binary);

    if (!file.is_open())
        return "";

    unique_ptr<
        EVP_MD_CTX,
        decltype(&EVP_MD_CTX_free)
    > context(
        EVP_MD_CTX_new(),
        EVP_MD_CTX_free
    );

    if (!context)
        return "";

    if (EVP_DigestInit_ex(
            context.get(),
            EVP_sha256(),
            nullptr
        ) != 1) {

        return "";
    }

    array<char, 8192> buffer;

    uintmax_t totalRead = 0;

    while (file) {

        file.read(buffer.data(), buffer.size());

        streamsize bytesRead = file.gcount();

        if (bytesRead > 0) {

            uintmax_t count =
                static_cast<uintmax_t>(bytesRead);

            if (count > expectedSize ||
                totalRead > expectedSize - count) {

                return "";
            }

            totalRead += count;

            if (EVP_DigestUpdate(
                    context.get(),
                    buffer.data(),
                    bytesRead
                ) != 1) {

                return "";
            }
        }
    }

    if (file.bad() ||
        !file.eof() ||
        totalRead != expectedSize) {

        return "";
    }

    if (fs::file_size(path, ec) != expectedSize || ec)
        return "";

    unsigned char hash[EVP_MAX_MD_SIZE];

    unsigned int hashLength = 0;

    if (EVP_DigestFinal_ex(
            context.get(),
            hash,
            &hashLength
        ) != 1) {

        return "";
    }

    if (hashLength != 32)
        return "";

    const char* hex = "0123456789abcdef";

    string result;

    result.reserve(hashLength * 2);

    for (unsigned int i = 0; i < hashLength; i++) {

        result += hex[hash[i] >> 4];

        result += hex[hash[i] & 15];
    }

    return result;
}


// SHA-256 with persistent fingerprint caching

static string calculateSHA256(
    const fs::path& path,
    uintmax_t expectedSize
) {

    return FingerprintCache::instance().cachedSHA256(
        path,
        expectedSize,
        [&]() {

            return calculateSHA256Uncached(
                path,
                expectedSize
            );
        }
    );
}


// Binary verification result

enum class CompareResult {

    Match,
    Different,
    Error
};


// Verify files byte by byte

static CompareResult compareFiles(
    const fs::path& first,
    const fs::path& second,
    uintmax_t expectedSize
) {

    ifstream file1(first, ios::binary);
    ifstream file2(second, ios::binary);

    if (!file1.is_open() || !file2.is_open())
        return CompareResult::Error;

    array<char, 8192> buffer1;
    array<char, 8192> buffer2;

    uintmax_t remaining = expectedSize;

    while (remaining > 0) {

        size_t chunk = static_cast<size_t>(
            min<uintmax_t>(
                remaining,
                buffer1.size()
            )
        );

        streamsize requested =
            static_cast<streamsize>(chunk);

        file1.read(buffer1.data(), requested);
        file2.read(buffer2.data(), requested);

        if (file1.bad() ||
            file2.bad() ||
            file1.gcount() != requested ||
            file2.gcount() != requested) {

            return CompareResult::Error;
        }

        if (memcmp(
                buffer1.data(),
                buffer2.data(),
                chunk
            ) != 0) {

            return CompareResult::Different;
        }

        remaining -= chunk;
    }

    int firstExtra = file1.peek();
    int secondExtra = file2.peek();

    if (file1.bad() ||
        file2.bad() ||
        !file1.eof() ||
        !file2.eof() ||
        firstExtra != ifstream::traits_type::eof() ||
        secondExtra != ifstream::traits_type::eof()) {

        return CompareResult::Error;
    }

    return CompareResult::Match;
}


// Main duplicate detection algorithm

DuplicateReport findDuplicateFiles(
    const vector<FileInfo>& files
) {

    DuplicateReport report;

    // Step 1: Group files by size

    using SizeMap =
        unordered_map<uintmax_t, vector<size_t>>;

    SizeMap sizeGroups;

    for (size_t i = 0; i < files.size(); i++) {

        sizeGroups[files[i].size].push_back(i);
    }


    // Step 2: Select potential duplicates

    vector<size_t> candidates;

    for (const SizeMap::value_type& entry : sizeGroups) {

        if (entry.second.size() == 1) {

            report.filesSkippedBySize++;

            continue;
        }

        for (size_t index : entry.second) {

            candidates.push_back(index);
        }
    }

    vector<string> hashes(files.size());


    // Step 3: Parallel SHA-256 hashing

    size_t workerCount = parallelFor(
        candidates.size(),
        [&](size_t taskIndex) {

            size_t fileIndex =
                candidates[taskIndex];

            hashes[fileIndex] = calculateSHA256(
                files[fileIndex].fullPath,
                files[fileIndex].size
            );
        }
    );

    cout << "\nDuplicate detection workers: "
         << workerCount << endl;


    // Count successfully obtained fingerprints

    for (size_t index : candidates) {

        if (hashes[index].empty()) {

            report.hashFailures++;
        }
        else {

            report.filesHashed++;
        }
    }


    // Step 4: Group files by SHA-256 within
    // each same-size group

    using HashMap =
        unordered_map<string, vector<size_t>>;

    for (const SizeMap::value_type& sizeEntry
         : sizeGroups) {

        if (sizeEntry.second.size() < 2)
            continue;

        HashMap hashGroups;

        for (size_t index : sizeEntry.second) {

            if (!hashes[index].empty()) {

                hashGroups[hashes[index]].push_back(
                    index
                );
            }
        }


        // Step 5: Confirm exact duplicates

        for (const HashMap::value_type& hashEntry
             : hashGroups) {

            if (hashEntry.second.size() < 2)
                continue;

            vector<vector<size_t>> verifiedGroups;


            for (size_t index : hashEntry.second) {

                bool skipFile = false;


                // Check for aliases and hard links

                for (const vector<size_t>& group
                     : verifiedGroups) {

                    for (size_t existingIndex : group) {

                        error_code ec;

                        bool sameFile = fs::equivalent(
                            files[index].fullPath,
                            files[existingIndex].fullPath,
                            ec
                        );

                        if (ec) {

                            report.identityFailures++;

                            skipFile = true;

                            break;
                        }

                        if (sameFile) {

                            report.aliasesSkipped++;

                            skipFile = true;

                            break;
                        }
                    }

                    if (skipFile)
                        break;
                }

                if (skipFile)
                    continue;


                // Compare against verified groups

                bool matched = false;

                for (vector<size_t>& group
                     : verifiedGroups) {

                    size_t representative = group[0];

                    report.verificationComparisons++;

                    CompareResult result = compareFiles(
                        files[index].fullPath,
                        files[representative].fullPath,
                        sizeEntry.first
                    );

                    if (result == CompareResult::Error) {

                        report.verificationFailures++;

                        skipFile = true;

                        break;
                    }

                    if (result == CompareResult::Match) {

                        group.push_back(index);

                        matched = true;

                        break;
                    }
                }

                if (!skipFile && !matched) {

                    verifiedGroups.push_back(
                        vector<size_t>{index}
                    );
                }
            }


            // Store only verified duplicate groups

            for (const vector<size_t>& group
                 : verifiedGroups) {

                if (group.size() < 2)
                    continue;

                DuplicateGroup duplicate;

                duplicate.hash = hashEntry.first;

                duplicate.fileSize = sizeEntry.first;

                duplicate.fileIndices = group;

                report.groups.push_back(duplicate);
            }
        }
    }


    // Sort groups by file size

    sort(
        report.groups.begin(),
        report.groups.end(),
        [](const DuplicateGroup& first,
           const DuplicateGroup& second) {

            return first.fileSize > second.fileSize;
        }
    );

    return report;
}