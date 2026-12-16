#include "command_parser.h"
#include "database.h"

#include <exception>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " <<argv[0]
                  << " <database-file>\n";
        return 1;
    }
    try {
        Database database(argv[1]);
        std::string line;

        std::cout << "Key-value database\n"
                  << "Commands: SET key value | GET key | DEL key | COMPACT | EXIT\n"
                  << "Database file: "<< argv[1] << '\n';

        while (std::cout << "> " << std::flush,
               std::getline(std::cin, line)) {

            const auto command = parse_command(line);

            if (!command) {
                std::cout << "Error: Invalid command\n";
                continue;
            }

            switch (command->type) {
                case CommandType::Set:
                    database.set(command->key, command->value);
                    std::cout << "OK\n";
                    break;

                case CommandType::Get: {
                    const auto value = database.get(command->key);

                    if (value) {
                        std::cout << *value << "\n";
                    } else {
                        std::cout << "NOT FOUND\n";
                    }

                    break;
                }

                case CommandType::Delete:
                    std::cout << (
                        database.remove(command->key)
                            ? "OK\n"
                            : "NOT FOUND\n");
                    break;

                case CommandType::Compact:
                    database.compact();
                    std::cout << "OK\n";
                    break;

                case CommandType::Exit:
                    return 0;
            }
        }

        if (std::cin.bad() ||
            (std::cin.fail() && !std::cin.eof())) {

            std::cerr << "ERROR: Could not read input\n";
            return 1;
        }

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "ERROR: " << error.what() << '\n';
        return 1;
    }
}
