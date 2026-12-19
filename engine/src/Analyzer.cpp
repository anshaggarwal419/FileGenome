
#include "Analyzer.h"

#include <queue>
#include <algorithm>
#include <functional>
#include <utility>
#include <cctype>

using namespace std;

// Classify file based on extension
string getCategory(string extension) {

    for (char &ch : extension) {

        ch = static_cast<char>(
            tolower(static_cast<unsigned char>(ch))
        );
    }

    static const unordered_map<string, string> types = {

        {".jpg", "Images"},
        {".jpeg", "Images"},
        {".png", "Images"},
        {".gif", "Images"},
        {".webp", "Images"},

        {".mp4", "Videos"},
        {".mkv", "Videos"},
        {".avi", "Videos"},
        {".mov", "Videos"},

        {".mp3", "Audio"},
        {".wav", "Audio"},
        {".flac", "Audio"},

        {".pdf", "Documents"},
        {".docx", "Documents"},
        {".doc", "Documents"},
        {".txt", "Documents"},
        {".pptx", "Documents"},
        {".xlsx", "Documents"},

        {".zip", "Archives"},
        {".rar", "Archives"},
        {".7z", "Archives"},

        {".cpp", "Code"},
        {".c", "Code"},
        {".h", "Code"},
        {".py", "Code"},
        {".java", "Code"},
        {".js", "Code"},
        {".html", "Code"},
        {".css", "Code"},

        {".exe", "Applications"},
        {".msi", "Applications"}
    };

    if (types.find(extension) != types.end()) {

        return types.at(extension);
    }

    return "Others";
}

// Calculate category statistics
unordered_map<string, CategoryStats>
getCategoryStats(const vector<FileInfo> &files) {

    unordered_map<string, CategoryStats> stats;

    for (const FileInfo &file : files) {

        string category = getCategory(
            file.extension.string()
        );

        stats[category].count++;

        stats[category].totalSize += file.size;
    }

    return stats;
}

// Find top K largest files
vector<size_t> getTopKFiles(
    const vector<FileInfo> &files, size_t k) {

    vector<size_t> result;

    if (k == 0)
        return result;

    using HeapEntry = pair<uintmax_t, size_t>;

    priority_queue<
        HeapEntry,
        vector<HeapEntry>,
        greater<HeapEntry>
    > minHeap;

    for (size_t i = 0; i < files.size(); i++) {

        HeapEntry current = {files[i].size, i};

        if (minHeap.size() < k) {

            minHeap.push(current);
        }

        else if (files[i].size >
                 minHeap.top().first) {

            minHeap.pop();
            minHeap.push(current);
        }
    }

    while (!minHeap.empty()) {

        result.push_back(minHeap.top().second);

        minHeap.pop();
    }

    reverse(result.begin(), result.end());

    return result;
}

// Calculate total file size
uintmax_t getTotalSize(
    const vector<FileInfo> &files) {

    uintmax_t totalSize = 0;

    for (const FileInfo &file : files) {

        totalSize += file.size;
    }

    return totalSize;
}
