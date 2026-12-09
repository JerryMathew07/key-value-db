#include "command_parser.h"
#include "key_value_store.h"

#include <exception>
#include <iostream>
#include <string>

int main() {
    try {
        KeyValueStore store;
        std::string line;

        std::cout << "Key-value database\n"
                  << "Commands: SET key value | GET key | DEL key | EXIT\n"
                  << "Data is stored in memory and lost when you exit.\n";

        while (std::cout << "> " << std::flush,
               std::getline(std::cin, line)) {
            const auto command = parse_command(line);

            if (!command) {
                std::cout << "Error: Invalid command\n";
                continue;
            }

            switch (command->type) {
                case CommandType::Set:
                    store.set(command->key, command->value);
                    std::cout << "OK\n";
                    break;

                case CommandType::Get: {
                    const auto value = store.get(command->key);

                    if (value) {
                        std::cout << *value << "\n";
                    } else {
                        std::cout << "NOT FOUND\n";
                    }

                    break;
                }

                case CommandType::Delete:
                    std::cout << (
                        store.remove(command->key)
                            ? "OK\n"
                            : "NOT FOUND\n");
                    break;

                case CommandType::Exit:
                    return 0;
            }
        }

        if (std::cin.bad() || (std::cin.fail() && !std::cin.eof())) {
            std::cerr << "ERROR: Could not read input\n";
            return 1;
        }

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "ERROR: " << error.what() << '\n';
        return 1;
    }
}
