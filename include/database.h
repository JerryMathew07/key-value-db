#pragma once

#include "key_value_store.h"
#include "log_writer.h"

#include <filesystem>
#include <optional>
#include <string>

class Database {
public:
    explicit Database(const std::filesystem::path& path);

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void set(const std::string& key, const std::string& value);

    std::optional<std::string> get(const std::string& key) const;

    bool remove(const std::string& key);

private:
    void ensure_usable() const;

    KeyValueStore store_;
    std::optional<LogWriter> writer_;
    bool failed_ = false;
};
