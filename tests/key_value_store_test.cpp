#include "key_value_store.h"

#include <exception>
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* message) {
    if(!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        KeyValueStore store;

        require(!store.get("missing"),
                "A missing key should have no value");

        store.set("name", "Jerry");

        auto value = store.get("name");

        require(value &&  *value == "Jerry",
                "SET should store a retrievable value");

        store.set("name", "Mathew");
        value = store.get("name");

        require(value && *value == "Mathew",
                "SET should replace an existing value");

        store.set("city", "Buffalo");

        require(store.remove("name"),
                "Removing an existing key should return true");

        require(!store.get("name"),
                "A removed key should no longer exist");

        require(!store.remove("name"),
                "Removing a missing key should return false");

        value = store.get("city");

        require(value && *value == "Buffalo",
                "Removing one key should preserve other keys");

        store.set("empty", "");
        value = store.get("empty");

        require(value && value->empty(),
                "An empty value should remain distinguishable from a missing key");

        // The storage API treats keys as strings, including empty strings.
        store.set("", "empty-key");
        value = store.get("");

        require(value && *value == "empty-key",
                "The store should support an empty string key");

        std::cout << "All key-value store tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
