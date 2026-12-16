#include "log_compaction.h"

#include "file_io.h"
#include "log_record.h"
#include "log_writer.h"

#include <cerrno>
#include <cstdlib>
#include <string>
#include <system_error>
#include <unistd.h>

void compact_log_file(
    const std::filesystem::path& path,
    const KeyValueStore& store) {

    const auto parent = path.has_parent_path()
        ? path.parent_path()
        : std::filesystem::path(".");

    // Keep the temporary file on the same filesystem.
    std::string temporary_path =
        (parent / (path.filename().string() + ".compact-XXXXXX")).string();

    const int fd = ::mkstemp(temporary_path.data());

    if (fd == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Could not create temporary compaction log");
    }

    try {
        {
            // Owns fd, including cleanup if construction throws.
            LogWriter output(fd);

            for (const auto& entry : store.entries()) {
                output.append({
                    LogOperation::Set,
                    entry.first,
                    entry.second
                });
            }
        }

        // The temporary writer has synchronized and closed its file.
        std::filesystem::rename(temporary_path, path);

        file_io::sync_directory(parent);
    } catch (...) {
        // Descriptor cleanup belongs to LogWriter.
        // Remove the temporary name if replacement has not occurred.
        ::unlink(temporary_path.c_str());
        throw;
    }
}
