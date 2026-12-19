
#include "Scanner.h"

#include <system_error>
#include <stdexcept>

using namespace std;
namespace fs = std::filesystem;

vector<FileInfo> scanDirectory(
    const fs::path &folderPath) {

    vector<FileInfo> files;

    error_code ec;

    // Validate the directory
    if (!fs::is_directory(folderPath, ec) || ec) {

        throw runtime_error("Invalid folder path!");
    }

    // Recursively traverse the directory
    for (const fs::directory_entry &entry :
         fs::recursive_directory_iterator(
             folderPath,
             fs::directory_options::skip_permission_denied)) {

        if (!entry.is_regular_file(ec) || ec)
            continue;

        uintmax_t size = entry.file_size(ec);

        if (ec)
            continue;

        FileInfo file;

        file.name = entry.path().filename();
        file.fullPath = entry.path();
        file.extension = entry.path().extension();
        file.size = size;

        files.push_back(file);
    }

    return files;
}
