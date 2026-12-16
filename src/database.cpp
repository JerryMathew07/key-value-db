#include "database.h"

#include "log_compaction.h"
#include "log_record.h"
#include "log_recovery.h"

#include <stdexcept>
#include <system_error>

namespace {

void validate_database_path(const std::filesystem::path& path) {
    namespace fs = std::filesystem;

    std::error_code error;
    const auto status = fs::symlink_status(path, error);

    // A missing file is allowed: LogWriter will create it.
    if (status.type() == fs::file_type::not_found) {
        return;
    }

    if (error) {
        throw std::system_error(
            error, "Could not inspect database path");
    }

    if (fs::is_symlink(status)) {
        throw std::runtime_error(
            "Database path must not be a symbolic link");
    }

    if (!fs::is_regular_file(status)) {
        throw std::runtime_error(
            "Database path must refer to a regular file");
    }

    if (fs::hard_link_count(path) > 1) {
        throw std::runtime_error(
            "Database file must not have multiple hard links");
    }
}

} // namespace

Database::Database(const std::filesystem::path& path)
    : path_(std::filesystem::absolute(path)) {

    // Validate before recovery, which can truncate an incomplete tail.
    validate_database_path(path_);
    recover_log_file(path_, store_);

    // Start writing only after recovery has completed successfully.
    writer_.emplace(path_);
}

void Database::ensure_usable() const {
    if (failed_) {
        throw std::runtime_error(
            "Database is unusable after a mutation failure; reopen it");
    }
}

void Database::set(
    const std::string& key,
    const std::string& value) {

    ensure_usable();

    const LogRecord record{
        LogOperation::Set, key, value
    };

    try {
        // Persist the operation before changing memory.
        writer_->append(record);
        store_.set(key, value);
    } catch (...) {
        failed_ = true;
        throw;
    }
}

std::optional<std::string> Database::get(
    const std::string& key) const {

    ensure_usable();

    return store_.get(key);
}

bool Database::remove(const std::string& key) {
    ensure_usable();

    // Deleting a missing key does not change the database.
    if (!store_.get(key)) {
        return false;
    }

    const LogRecord record{
        LogOperation::Delete, key, ""
    };

    try {
        writer_->append(record);
        return store_.remove(key);
    } catch (...) {
        failed_ = true;
        throw;
    }
}

void Database::compact() {
    ensure_usable();

    // Destroy the writer for the original file.
    writer_.reset();

    try {
        compact_log_file(path_, store_);

        // Open a writer for the replacement file.
        writer_.emplace(path_);
    } catch (...) {
        failed_ = true;
        throw;
    }
}
