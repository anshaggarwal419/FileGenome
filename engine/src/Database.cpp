
#include "Database.h"
#include "Analyzer.h"

#include <sqlite3.h>

#include <memory>
#include <stdexcept>
#include <limits>
#include <string>

using namespace std;
namespace fs = std::filesystem;

// Execute SQL statements
static void execute(sqlite3 *db, const char *sql) {

    char *error = nullptr;

    if (sqlite3_exec(
            db, sql, nullptr, nullptr, &error
        ) != SQLITE_OK) {

        string message =
            error ? error : sqlite3_errmsg(db);

        sqlite3_free(error);

        throw runtime_error(message);
    }
}

// Convert unsigned file size to SQLite integer
static sqlite3_int64 asInteger(uintmax_t value) {

    if (value > static_cast<uintmax_t>(
            numeric_limits<sqlite3_int64>::max())) {

        throw runtime_error("SQLite integer overflow");
    }

    return static_cast<sqlite3_int64>(value);
}

// Prepared statement wrapper
class Statement {

private:

    sqlite3 *db;

    sqlite3_stmt *stmt = nullptr;

    void check(int result) {

        if (result != SQLITE_OK) {

            throw runtime_error(sqlite3_errmsg(db));
        }
    }

public:

    Statement(sqlite3 *database, const char *sql)
        : db(database) {

        int result = sqlite3_prepare_v2(
            db, sql, -1, &stmt, nullptr
        );

        if (result != SQLITE_OK) {

            sqlite3_finalize(stmt);

            throw runtime_error(sqlite3_errmsg(db));
        }
    }

    ~Statement() {

        sqlite3_finalize(stmt);
    }

    Statement(const Statement &) = delete;

    Statement &operator=(const Statement &) = delete;

    void bindInteger(int index, sqlite3_int64 value) {

        check(sqlite3_bind_int64(stmt, index, value));
    }

    void bindText(int index, const string &value) {

        check(sqlite3_bind_text(
            stmt,
            index,
            value.c_str(),
            -1,
            SQLITE_TRANSIENT
        ));
    }

    void bindDouble(int index, double value) {

        check(sqlite3_bind_double(stmt, index, value));
    }

    void bindNull(int index) {

        check(sqlite3_bind_null(stmt, index));
    }

    void run() {

        if (sqlite3_step(stmt) != SQLITE_DONE) {

            throw runtime_error(sqlite3_errmsg(db));
        }

        check(sqlite3_reset(stmt));

        check(sqlite3_clear_bindings(stmt));
    }
};

// Create database schema
static void createTables(sqlite3 *db) {

    execute(db, R"(

        CREATE TABLE IF NOT EXISTS scans (

            id INTEGER PRIMARY KEY,

            root_path TEXT NOT NULL,

            scanned_at TEXT NOT NULL
                DEFAULT CURRENT_TIMESTAMP,

            file_count INTEGER NOT NULL,

            total_bytes INTEGER NOT NULL,

            duplicate_groups INTEGER NOT NULL,

            redundant_bytes INTEGER NOT NULL,

            similar_pairs INTEGER NOT NULL,

            family_count INTEGER NOT NULL,

            omitted_similarity_pairs INTEGER NOT NULL,

            scan_seconds REAL NOT NULL,

            duplicate_seconds REAL NOT NULL,

            image_seconds REAL NOT NULL,

            graph_seconds REAL NOT NULL
        );

        CREATE TABLE IF NOT EXISTS files (

            scan_id INTEGER NOT NULL,

            file_index INTEGER NOT NULL,

            name TEXT NOT NULL,

            path TEXT NOT NULL,

            extension TEXT NOT NULL,

            size_bytes INTEGER NOT NULL,

            category TEXT NOT NULL,

            sha256 TEXT,

            duplicate_group INTEGER,

            family_id INTEGER,

            PRIMARY KEY (scan_id, file_index),

            FOREIGN KEY (scan_id)
                REFERENCES scans(id)
                ON DELETE CASCADE
        );

        CREATE TABLE IF NOT EXISTS relationships (

            scan_id INTEGER NOT NULL,

            source_index INTEGER NOT NULL,

            target_index INTEGER NOT NULL,

            relationship_type TEXT NOT NULL,

            distance INTEGER,

            PRIMARY KEY (
                scan_id,
                source_index,
                target_index,
                relationship_type
            ),

            FOREIGN KEY (scan_id, source_index)
                REFERENCES files(scan_id, file_index)
                ON DELETE CASCADE,

            FOREIGN KEY (scan_id, target_index)
                REFERENCES files(scan_id, file_index)
                ON DELETE CASCADE
        );

        CREATE INDEX IF NOT EXISTS idx_file_name
            ON files(scan_id, name);

        CREATE INDEX IF NOT EXISTS idx_file_category
            ON files(scan_id, category);

        CREATE INDEX IF NOT EXISTS idx_file_size
            ON files(scan_id, size_bytes);

        CREATE INDEX IF NOT EXISTS idx_duplicate_group
            ON files(scan_id, duplicate_group);

        CREATE INDEX IF NOT EXISTS idx_file_family
            ON files(scan_id, family_id);

    )");
}

// Save the complete scan
int64_t saveScan(
    const fs::path &databasePath,
    const fs::path &rootPath,
    const vector<FileInfo> &files,
    const DuplicateReport &duplicates,
    const ImageReport &images,
    const GraphReport &graph,
    const ScanMetrics &metrics) {

    // Create database directory if required
    if (databasePath.has_parent_path()) {

        fs::create_directories(
            databasePath.parent_path()
        );
    }

    // Open SQLite database
    sqlite3 *rawDatabase = nullptr;

    int result = sqlite3_open_v2(
        databasePath.u8string().c_str(),
        &rawDatabase,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
        nullptr
    );

    unique_ptr<sqlite3, decltype(&sqlite3_close)>
        connection(rawDatabase, sqlite3_close);

    if (result != SQLITE_OK || !connection) {

        throw runtime_error(
            rawDatabase ?
            sqlite3_errmsg(rawDatabase) :
            "Unable to open database"
        );
    }

    sqlite3 *db = connection.get();

    sqlite3_busy_timeout(db, 5000);

    execute(db, "PRAGMA foreign_keys = ON;");

    createTables(db);

    // Map duplicate group IDs to file indices
    vector<size_t> groupIds(files.size(), 0);

    vector<string> hashes(files.size());

    for (size_t i = 0;
         i < duplicates.groups.size(); i++) {

        const DuplicateGroup &group =
            duplicates.groups[i];

        for (size_t index : group.fileIndices) {

            groupIds.at(index) = i + 1;

            hashes.at(index) = group.hash;
        }
    }

    // Map family IDs to file indices
    vector<size_t> familyIds(files.size(), 0);

    for (size_t i = 0;
         i < graph.families.size(); i++) {

        for (size_t index : graph.families[i]) {

            familyIds.at(index) = i + 1;
        }
    }

    // Begin transaction
    execute(db, "BEGIN IMMEDIATE;");

    try {

        // Insert scan summary
        Statement scanStmt(db, R"(

            INSERT INTO scans (

                root_path,
                file_count,
                total_bytes,
                duplicate_groups,
                redundant_bytes,
                similar_pairs,
                family_count,
                omitted_similarity_pairs,
                scan_seconds,
                duplicate_seconds,
                image_seconds,
                graph_seconds

            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);

        )");

        scanStmt.bindText(
            1, fs::absolute(rootPath).u8string()
        );

        scanStmt.bindInteger(
            2, asInteger(files.size())
        );

        scanStmt.bindInteger(
            3, asInteger(getTotalSize(files))
        );

        scanStmt.bindInteger(
            4, asInteger(duplicates.groups.size())
        );

        scanStmt.bindInteger(
            5, asInteger(metrics.redundantBytes)
        );

        scanStmt.bindInteger(
            6, asInteger(images.totalMatches)
        );

        scanStmt.bindInteger(
            7, asInteger(graph.families.size())
        );

        scanStmt.bindInteger(
            8, asInteger(graph.omittedSimilarityPairs)
        );

        scanStmt.bindDouble(9, metrics.scanTime);
        scanStmt.bindDouble(10, metrics.duplicateTime);
        scanStmt.bindDouble(11, metrics.imageTime);
        scanStmt.bindDouble(12, metrics.graphTime);

        scanStmt.run();

        // Retrieve automatically generated scan ID
        sqlite3_int64 scanId =
            sqlite3_last_insert_rowid(db);

        // Insert file metadata
        Statement fileStmt(db, R"(

            INSERT INTO files (

                scan_id,
                file_index,
                name,
                path,
                extension,
                size_bytes,
                category,
                sha256,
                duplicate_group,
                family_id

            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);

        )");

        for (size_t i = 0; i < files.size(); i++) {

            const FileInfo &file = files[i];

            fileStmt.bindInteger(1, scanId);

            fileStmt.bindInteger(2, asInteger(i));

            fileStmt.bindText(
                3, file.name.u8string()
            );

            fileStmt.bindText(
                4, fs::absolute(file.fullPath).u8string()
            );

            fileStmt.bindText(
                5, file.extension.u8string()
            );

            fileStmt.bindInteger(
                6, asInteger(file.size)
            );

            fileStmt.bindText(
                7, getCategory(file.extension.u8string())
            );

            if (groupIds[i] != 0) {

                fileStmt.bindText(8, hashes[i]);

                fileStmt.bindInteger(
                    9, asInteger(groupIds[i])
                );
            }

            else {

                fileStmt.bindNull(8);

                fileStmt.bindNull(9);
            }

            if (familyIds[i] != 0) {

                fileStmt.bindInteger(
                    10, asInteger(familyIds[i])
                );
            }

            else {

                fileStmt.bindNull(10);
            }

            fileStmt.run();
        }

        // Insert graph relationships
        Statement edgeStmt(db, R"(

            INSERT INTO relationships (

                scan_id,
                source_index,
                target_index,
                relationship_type,
                distance

            ) VALUES (?, ?, ?, ?, ?);

        )");

        for (const RelationshipEdge &edge : graph.edges) {

            edgeStmt.bindInteger(1, scanId);

            edgeStmt.bindInteger(
                2, asInteger(edge.from)
            );

            edgeStmt.bindInteger(
                3, asInteger(edge.to)
            );

            if (edge.type ==
                RelationshipType::ExactDuplicate) {

                edgeStmt.bindText(4, "exact_duplicate");
            }

            else {

                edgeStmt.bindText(4, "similar_image");
            }

            if (edge.distance.has_value()) {

                edgeStmt.bindInteger(
                    5, edge.distance.value()
                );
            }

            else {

                edgeStmt.bindNull(5);
            }

            edgeStmt.run();
        }

        // Commit all changes together
        execute(db, "COMMIT;");

        return static_cast<int64_t>(scanId);
    }

    catch (...) {

        // Undo incomplete transaction
        sqlite3_exec(
            db, "ROLLBACK;", nullptr, nullptr, nullptr
        );

        throw;
    }
}
