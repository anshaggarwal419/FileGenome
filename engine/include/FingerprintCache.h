#pragma once

#include <sqlite3.h>

#include <filesystem>
#include <string>
#include <optional>
#include <mutex>
#include <atomic>
#include <memory>
#include <iostream>
#include <cstdint>
#include <cstdlib>
#include <charconv>

class FingerprintCache {

private:

    sqlite3* db = nullptr;

    std::mutex cacheMutex;

    std::atomic<size_t> hits{0};
    std::atomic<size_t> misses{0};
    std::atomic<size_t> stored{0};

    struct FileStamp {

        std::string path;
        uintmax_t size;
        std::string modified;

        bool operator==(const FileStamp& other) const {

            return path == other.path &&
                   size == other.size &&
                   modified == other.modified;
        }
    };

    FingerprintCache() {

        const char* disabled =
            std::getenv("FILEGENOME_DISABLE_CACHE");

        if (disabled &&
            std::string(disabled) == "1") {
            return;
        }

        int result = sqlite3_open_v2(
            "database/fingerprints.db",
            &db,
            SQLITE_OPEN_READWRITE |
            SQLITE_OPEN_CREATE |
            SQLITE_OPEN_FULLMUTEX,
            nullptr
        );

        if (result != SQLITE_OK) {

            sqlite3_close(db);
            db = nullptr;
            return;
        }

        sqlite3_busy_timeout(db, 3000);

        const char* sql = R"(
            CREATE TABLE IF NOT EXISTS fingerprints (
                path TEXT NOT NULL,
                algorithm TEXT NOT NULL,
                size_bytes TEXT NOT NULL,
                modified TEXT NOT NULL,
                fingerprint TEXT NOT NULL,
                PRIMARY KEY(path, algorithm)
            );
        )";

        if (sqlite3_exec(
                db, sql, nullptr, nullptr, nullptr
            ) != SQLITE_OK) {

            sqlite3_close(db);
            db = nullptr;
        }
    }

    static std::optional<FileStamp> getStamp(
        const std::filesystem::path& path
    ) {

        std::error_code ec;

        std::filesystem::path absolutePath =
            std::filesystem::absolute(path, ec);

        if (ec)
            return std::nullopt;

        uintmax_t size =
            std::filesystem::file_size(path, ec);

        if (ec)
            return std::nullopt;

        std::filesystem::file_time_type modified =
            std::filesystem::last_write_time(path, ec);

        if (ec)
            return std::nullopt;

        return FileStamp{
            absolutePath.lexically_normal().string(),
            size,
            std::to_string(
                modified.time_since_epoch().count()
            )
        };
    }

    static bool bindText(
        sqlite3_stmt* statement,
        int position,
        const std::string& value
    ) {

        return sqlite3_bind_text(
            statement,
            position,
            value.c_str(),
            -1,
            SQLITE_TRANSIENT
        ) == SQLITE_OK;
    }

    std::optional<std::string> lookup(
        const FileStamp& stamp,
        const std::string& algorithm
    ) {

        std::lock_guard<std::mutex> lock(cacheMutex);

        const char* sql = R"(
            SELECT fingerprint
            FROM fingerprints
            WHERE path = ?
              AND algorithm = ?
              AND size_bytes = ?
              AND modified = ?
        )";

        sqlite3_stmt* raw = nullptr;

        int result = sqlite3_prepare_v2(
            db, sql, -1, &raw, nullptr
        );

        std::unique_ptr<
            sqlite3_stmt,
            decltype(&sqlite3_finalize)
        > statement(raw, sqlite3_finalize);

        if (result != SQLITE_OK)
            return std::nullopt;

        if (!bindText(raw, 1, stamp.path) ||
            !bindText(raw, 2, algorithm) ||
            !bindText(raw, 3, std::to_string(stamp.size)) ||
            !bindText(raw, 4, stamp.modified)) {

            return std::nullopt;
        }

        if (sqlite3_step(raw) == SQLITE_ROW) {

            const unsigned char* value =
                sqlite3_column_text(raw, 0);

            if (value) {

                return std::string(
                    reinterpret_cast<const char*>(value)
                );
            }
        }

        return std::nullopt;
    }

    void save(
        const FileStamp& stamp,
        const std::string& algorithm,
        const std::string& fingerprint
    ) {

        std::lock_guard<std::mutex> lock(cacheMutex);

        const char* sql = R"(
            INSERT INTO fingerprints (
                path,
                algorithm,
                size_bytes,
                modified,
                fingerprint
            )
            VALUES (?, ?, ?, ?, ?)

            ON CONFLICT(path, algorithm)
            DO UPDATE SET
                size_bytes = excluded.size_bytes,
                modified = excluded.modified,
                fingerprint = excluded.fingerprint
        )";

        sqlite3_stmt* raw = nullptr;

        int result = sqlite3_prepare_v2(
            db, sql, -1, &raw, nullptr
        );

        std::unique_ptr<
            sqlite3_stmt,
            decltype(&sqlite3_finalize)
        > statement(raw, sqlite3_finalize);

        if (result != SQLITE_OK)
            return;

        if (!bindText(raw, 1, stamp.path) ||
            !bindText(raw, 2, algorithm) ||
            !bindText(raw, 3, std::to_string(stamp.size)) ||
            !bindText(raw, 4, stamp.modified) ||
            !bindText(raw, 5, fingerprint)) {

            return;
        }

        if (sqlite3_step(raw) == SQLITE_DONE)
            stored++;
    }

    template<typename Function>

    std::optional<std::string> getOrCompute(
        const std::filesystem::path& path,
        const std::string& algorithm,
        std::optional<uintmax_t> expectedSize,
        Function compute
    ) {

        if (!db)
            return compute();

        std::optional<FileStamp> before =
            getStamp(path);

        if (!before)
            return compute();

        if (expectedSize &&
            before->size != *expectedSize) {

            return compute();
        }

        std::optional<std::string> cached =
            lookup(*before, algorithm);

        if (cached) {

            std::optional<FileStamp> current =
                getStamp(path);

            if (current && *current == *before) {

                hits++;

                return cached;
            }
        }

        misses++;

        std::optional<std::string> fingerprint =
            compute();

        std::optional<FileStamp> after =
            getStamp(path);

        if (fingerprint &&
            after &&
            *before == *after) {

            save(*after, algorithm, *fingerprint);
        }

        return fingerprint;
    }

public:

    FingerprintCache(const FingerprintCache&) = delete;

    FingerprintCache& operator=(
        const FingerprintCache&
    ) = delete;

    ~FingerprintCache() {

        if (db)
            sqlite3_close(db);
    }

    static FingerprintCache& instance() {

        static FingerprintCache cache;

        return cache;
    }

    template<typename Function>

    std::string cachedSHA256(
        const std::filesystem::path& path,
        uintmax_t expectedSize,
        Function compute
    ) {

        std::optional<std::string> result =
            getOrCompute(
                path,
                "sha256-v1",
                expectedSize,
                [&]() -> std::optional<std::string> {

                    std::string hash = compute();

                    if (hash.empty())
                        return std::nullopt;

                    return hash;
                }
            );

        return result.value_or("");
    }

    template<typename Function>

    std::optional<uint64_t> cachedDHash(
        const std::filesystem::path& path,
        Function compute
    ) {

        std::optional<std::string> result =
            getOrCompute(
                path,
                "dhash-64-v1",
                std::nullopt,
                [&]() -> std::optional<std::string> {

                    std::optional<uint64_t> hash =
                        compute();

                    if (!hash)
                        return std::nullopt;

                    return std::to_string(*hash);
                }
            );

        if (!result)
            return std::nullopt;

        uint64_t hash = 0;

        const char* begin = result->data();

        const char* end =
            begin + result->size();

        std::from_chars_result parsed =
            std::from_chars(begin, end, hash);

        if (parsed.ec != std::errc() ||
            parsed.ptr != end) {

            return compute();
        }

        return hash;
    }

    void printStats() const {

        std::cout << "\n===== Fingerprint Cache =====\n";

        if (!db) {

            std::cout << "Cache disabled or unavailable\n";
            return;
        }

        size_t hitCount = hits.load();
        size_t missCount = misses.load();

        std::cout << "Cache hits: "
                  << hitCount << std::endl;

        std::cout << "Cache misses: "
                  << missCount << std::endl;

        std::cout << "Fingerprints stored: "
                  << stored.load() << std::endl;

        size_t total = hitCount + missCount;

        double hitRate = total == 0 ? 0.0 :
            100.0 * hitCount / total;

        std::cout << "Cache hit rate: "
                  << hitRate << "%" << std::endl;
    }
};