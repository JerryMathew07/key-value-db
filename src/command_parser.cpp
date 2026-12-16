#include "command_parser.h"

#include <sstream>

std::optional<Command> parse_command(const std::string& line) {
    std::istringstream input(line);
    std::string operation;

    if (!(input >> operation)) {
        return std::nullopt;
    }

    if (operation == "SET") {
        std::string key;
        std::string value;

        if (!(input >> key)) {
            return std::nullopt;
        }

        if (!std::getline(input >> std::ws, value) || value.empty()) {
            return std::nullopt;
        }

        return Command{CommandType::Set, key, value};
    }

    if (operation == "GET" || operation == "DEL") {
        std::string key;
        std::string extra;

        if (!(input >> key) || (input >> extra)) {
            return std::nullopt;
        }

        const CommandType type =
            operation == "GET" ? CommandType::Get : CommandType::Delete;

        return Command{type, key, ""};
    }

    if (operation == "EXIT" || operation == "COMPACT") {
        std::string extra;

        if (input >> extra) {
            return std::nullopt;
        }

        const CommandType type =
            operation == "EXIT" ? CommandType::Exit : CommandType::Compact;

        return Command{type, "", ""};
    }

    return std::nullopt;
}
