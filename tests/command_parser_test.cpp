#include "command_parser.h"

#include <iostream>
#include <stdexcept>
#include <string>

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        const auto set = parse_command("SET name Jerry Mathew");

        require(set.has_value(), "SET should parse");
        require(set->type == CommandType::Set, "Expected SET type");
        require(set->key == "name", "Expected SET key");
        require(set->value == "Jerry Mathew",
                "SET should preserve spaces within the value");

        const auto get = parse_command(" \tGET name \t");

        require(get.has_value(), "GET should allow surrounding whitespace");
        require(get->type == CommandType::Get, "Expected GET type");
        require(get->key == "name", "Expected GET key");

        const auto remove = parse_command("DEL name");

        require(remove.has_value(), "DEL should parse");
        require(remove->type == CommandType::Delete, "Expected DEL type");
        require(remove->key == "name", "Expected DEL key");

        const auto compact = parse_command(" \tCOMPACT \t");

        require(compact.has_value(), "COMPACT should parse");

        require(compact->type == CommandType::Compact,
                "Expected COMPACT type");

        require(compact->key.empty() && compact->value.empty(),
                "COMPACT should have no arguments");

        const auto exit = parse_command("EXIT");

        require(exit.has_value(), "EXIT should parse");
        require(exit->type == CommandType::Exit, "Expected EXIT type");

        const auto spaced_value = parse_command("SET key    hello   ");

        require(spaced_value.has_value(), "SET with whitespace should parse");
        require(spaced_value->value == "hello   ",
                "Skip leading value whitespace but preserve trailing spaces");

        for (const std::string line: {
                "",
                "   ",
                "UNKNOWN",
                "set name Jerry",
                "SET",
                "SET name",
                "SET name   ",
                "GET",
                "GET name extra",
                "DEL",
                "DEL name extra",
                "COMPACT extra",
                "compact",
                "EXIT extra"
            }) {
            require(!parse_command(line).has_value(),
                    "Should reject invalid input: " + line);
        }

        std::cout << "All command parser tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
