#pragma once

#include <optional>
#include <string>

enum class CommandType {
    Set,
    Get,
    Delete,
    Compact,
    Exit
};

struct Command {
    CommandType type;
    std::string key;
    std::string value;
};

std::optional<Command> parse_command(const std::string& line);
