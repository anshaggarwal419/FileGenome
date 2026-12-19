#include "FileInfo.h"
#include "Scanner.h"
#include "Analyzer.h"
#include "DuplicateFinder.h"
#include "ImageAnalyzer.h"
#include "RelationshipGraph.h"
#include "Database.h"
#include "FingerprintCache.h"

#include <iostream>
#include <vector>
#include <string>
#include <iomanip>
#include <unordered_map>
#include <filesystem>
#include <chrono>
#include <algorithm>
#include <exception>

using namespace std;

namespace fs = std::filesystem;

using Clock = chrono::steady_clock;


// Convert bytes to MiB

static double toMiB(uintmax_t bytes) {

    return bytes / (1024.0 * 1024.0);
}


// Calculate elapsed time in seconds

static double elapsedSeconds(
    Clock::time_point start,
    Clock::time_point end
) {

    return chrono::duration<double>(
        end - start
    ).count();
}


int main() {

    cout << "====================================\n";
    cout << "          FileGenome Engine         \n";
    cout << "====================================\n";

    string folderPath;

    cout << "\nEnter folder path to scan: ";

    getline(cin, folderPath);

    if (folderPath.empty()) {

        cerr << "Folder path cannot be empty.\n";

        return 1;
    }


    // Handle quoted Windows folder paths

    if (folderPath.size() >= 2 &&
        folderPath.front() == '"' &&
        folderPath.back() == '"') {

        folderPath = folderPath.substr(
            1,
            folderPath.size() - 2
        );
    }


    try {

        fs::path rootPath =
            fs::absolute(fs::u8path(folderPath));

        if (!fs::is_directory(rootPath)) {

            cerr << "Invalid folder path.\n";

            return 1;
        }

        ScanMetrics metrics;

        cout << fixed << setprecision(2);


        // =====================================
        // 1. FILE SCANNING
        // =====================================

        cout << "\n===== Scanning Files =====\n";

        Clock::time_point scanStart =
            Clock::now();

        vector<FileInfo> files =
            scanDirectory(rootPath);

        Clock::time_point scanEnd =
            Clock::now();

        metrics.scanTime = elapsedSeconds(
            scanStart,
            scanEnd
        );

        cout << "Files scanned: "
             << files.size() << endl;

        uintmax_t totalSize =
            getTotalSize(files);

        cout << "Total storage: "
             << toMiB(totalSize)
             << " MiB\n";


        // =====================================
        // 2. STORAGE ANALYSIS
        // =====================================

        cout << "\n===== Storage Analysis =====\n";

        unordered_map<string, CategoryStats>
            categoryStats = getCategoryStats(files);

        for (
            const pair<const string, CategoryStats>&
            entry : categoryStats
        ) {

            cout << "\nCategory: "
                 << entry.first << endl;

            cout << "Files: "
                 << entry.second.count << endl;

            cout << "Storage: "
                 << toMiB(entry.second.totalSize)
                 << " MiB\n";
        }


        // =====================================
        // 3. LARGEST FILES
        // =====================================

        cout << "\n===== Top 10 Largest Files =====\n";

        vector<size_t> largestFiles =
            getTopKFiles(files, 10);

        for (size_t index : largestFiles) {

            cout << "\nFile: "
                 << files[index].name.u8string()
                 << endl;

            cout << "Path: "
                 << files[index].fullPath.u8string()
                 << endl;

            cout << "Size: "
                 << toMiB(files[index].size)
                 << " MiB\n";
        }


        // =====================================
        // 4. EXACT DUPLICATE DETECTION
        // =====================================

        cout << "\n===== Exact Duplicate Detection =====\n";

        Clock::time_point duplicateStart =
            Clock::now();

        DuplicateReport duplicateReport =
            findDuplicateFiles(files);

        Clock::time_point duplicateEnd =
            Clock::now();

        metrics.duplicateTime = elapsedSeconds(
            duplicateStart,
            duplicateEnd
        );

        uintmax_t redundantBytes = 0;

        size_t duplicateFiles = 0;


        for (
            const DuplicateGroup& group
            : duplicateReport.groups
        ) {

            if (group.fileIndices.size() > 1) {

                size_t redundantCount =
                    group.fileIndices.size() - 1;

                redundantBytes +=
                    group.fileSize * redundantCount;

                duplicateFiles += redundantCount;
            }
        }

        metrics.redundantBytes = redundantBytes;

        cout << "\nDuplicate groups: "
             << duplicateReport.groups.size()
             << endl;

        cout << "Redundant file copies: "
             << duplicateFiles << endl;

        cout << "Estimated recoverable storage: "
             << toMiB(redundantBytes)
             << " MiB\n";


        // Display first 10 duplicate groups

        size_t groupsToDisplay = min(
            duplicateReport.groups.size(),
            static_cast<size_t>(10)
        );

        for (size_t i = 0; i < groupsToDisplay; i++) {

            const DuplicateGroup& group =
                duplicateReport.groups[i];

            cout << "\nDuplicate Group "
                 << i + 1 << endl;

            cout << "SHA-256: "
                 << group.hash << endl;

            cout << "File size: "
                 << toMiB(group.fileSize)
                 << " MiB\n";

            size_t count = min(
                group.fileIndices.size(),
                static_cast<size_t>(20)
            );

            for (size_t j = 0; j < count; j++) {

                size_t index = group.fileIndices[j];

                cout << " - "
                     << files[index].fullPath.u8string()
                     << endl;
            }

            if (count < group.fileIndices.size()) {

                cout << " ... more files omitted\n";
            }
        }


        // Duplicate detection statistics

        cout << "\n===== Duplicate Statistics =====\n";

        cout << "File fingerprints obtained: "
             << duplicateReport.filesHashed << endl;

        cout << "Files skipped by size filter: "
             << duplicateReport.filesSkippedBySize
             << endl;

        cout << "Hash failures: "
             << duplicateReport.hashFailures << endl;

        cout << "Aliases skipped: "
             << duplicateReport.aliasesSkipped << endl;

        cout << "Identity failures: "
             << duplicateReport.identityFailures
             << endl;

        cout << "Binary comparisons: "
             << duplicateReport.verificationComparisons
             << endl;

        cout << "Verification failures: "
             << duplicateReport.verificationFailures
             << endl;


        if (!files.empty()) {

            double avoided =
                100.0 *
                duplicateReport.filesSkippedBySize /
                files.size();

            cout << "Hashing avoided by size filter: "
                 << avoided << "%\n";
        }


        // =====================================
        // 5. SIMILAR IMAGE DETECTION
        // =====================================

        cout << "\n===== Similar Image Detection =====\n";

        Clock::time_point imageStart =
            Clock::now();

        ImageReport imageReport =
            findSimilarImages(files, 6);

        Clock::time_point imageEnd =
            Clock::now();

        metrics.imageTime = elapsedSeconds(
            imageStart,
            imageEnd
        );


        cout << "Image fingerprints obtained: "
             << imageReport.imagesHashed << endl;

        cout << "Images skipped: "
             << imageReport.imagesSkipped << endl;

        cout << "Recorded BK-Tree comparisons: "
             << imageReport.comparisons << endl;

        cout << "Total similar image pairs: "
             << imageReport.totalMatches << endl;

        cout << "Stored similar image pairs: "
             << imageReport.pairs.size() << endl;


        // Display first 20 similar image pairs

        size_t pairsToDisplay = min(
            imageReport.pairs.size(),
            static_cast<size_t>(20)
        );

        for (size_t i = 0; i < pairsToDisplay; i++) {

            const SimilarImagePair& pair =
                imageReport.pairs[i];

            cout << "\nSimilar Image Pair "
                 << i + 1 << endl;

            cout << "Image 1: "
                 << files[pair.firstIndex]
                        .fullPath.u8string()
                 << endl;

            cout << "Image 2: "
                 << files[pair.secondIndex]
                        .fullPath.u8string()
                 << endl;

            cout << "Hamming distance: "
                 << pair.distance << endl;
        }


        // =====================================
        // 6. FILE RELATIONSHIP GRAPH
        // =====================================

        cout << "\n===== File Relationship Graph =====\n";

        Clock::time_point graphStart =
            Clock::now();

        GraphReport graphReport =
            buildRelationshipGraph(
                files.size(),
                duplicateReport,
                imageReport
            );

        Clock::time_point graphEnd =
            Clock::now();

        metrics.graphTime = elapsedSeconds(
            graphStart,
            graphEnd
        );


        cout << "Relationship edges: "
             << graphReport.edges.size() << endl;

        cout << "Exact duplicate edges: "
             << graphReport.exactEdges << endl;

        cout << "Similar image edges: "
             << graphReport.similarEdges << endl;

        cout << "File families: "
             << graphReport.families.size() << endl;

        cout << "Isolated files: "
             << graphReport.isolatedFiles << endl;

        cout << "Omitted similarity pairs: "
             << graphReport.omittedSimilarityPairs
             << endl;


        // Display first 10 file families

        size_t familiesToDisplay = min(
            graphReport.families.size(),
            static_cast<size_t>(10)
        );

        for (size_t i = 0; i < familiesToDisplay; i++) {

            cout << "\nFile Family "
                 << i + 1 << endl;

            const vector<size_t>& family =
                graphReport.families[i];

            cout << "Files: "
                 << family.size() << endl;

            size_t familyFilesToDisplay = min(
                family.size(),
                static_cast<size_t>(20)
            );

            for (
                size_t j = 0;
                j < familyFilesToDisplay;
                j++
            ) {

                size_t index = family[j];

                cout << " - "
                     << files[index].fullPath.u8string()
                     << endl;
            }

            if (familyFilesToDisplay < family.size()) {

                cout << " ... more files omitted\n";
            }
        }


        // =====================================
        // 7. SAVE SCAN TO SQLITE DATABASE
        // =====================================

        cout << "\n===== Saving Scan Results =====\n";

        fs::create_directories("database");

        int64_t scanId = saveScan(
            "database/filegenome.db",
            rootPath,
            files,
            duplicateReport,
            imageReport,
            graphReport,
            metrics
        );

        cout << "Scan ID: "
             << scanId << endl;

        cout << "Database: database/filegenome.db\n";

        cout << "Scan stored successfully!\n";


        // =====================================
        // 8. FINGERPRINT CACHE STATISTICS
        // =====================================

        FingerprintCache::instance().printStats();


        // =====================================
        // 9. PERFORMANCE REPORT
        // =====================================

        cout << "\n===== Performance Report =====\n";

        cout << "File scanning: "
             << metrics.scanTime
             << " seconds\n";

        cout << "Duplicate detection: "
             << metrics.duplicateTime
             << " seconds\n";

        cout << "Image analysis: "
             << metrics.imageTime
             << " seconds\n";

        cout << "Relationship graph: "
             << metrics.graphTime
             << " seconds\n";

        double measuredTime =
            metrics.scanTime +
            metrics.duplicateTime +
            metrics.imageTime +
            metrics.graphTime;

        cout << "Measured engine time: "
             << measuredTime
             << " seconds\n";


        // =====================================
        // 10. FINAL SUMMARY
        // =====================================

        cout << "\n===== Final Scan Summary =====\n";

        cout << "Total files: "
             << files.size() << endl;

        cout << "Total storage: "
             << toMiB(totalSize)
             << " MiB\n";

        cout << "Duplicate groups: "
             << duplicateReport.groups.size()
             << endl;

        cout << "Estimated recoverable storage: "
             << toMiB(redundantBytes)
             << " MiB\n";

        cout << "Similar image pairs: "
             << imageReport.totalMatches << endl;

        cout << "File families: "
             << graphReport.families.size()
             << endl;

        cout << "\nScan completed successfully!\n";

        return 0;
    }

    catch (const exception& error) {

        cerr << "\nError: "
             << error.what()
             << endl;

        return 1;
    }
}