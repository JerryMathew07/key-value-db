#include "key_value_store.h"

void KeyValueStore::set(
    const std::string& key,
    const std::string& value) {

    entries_.insert_or_assign(key, value);
}

std::optional<std::string> KeyValueStore::get(
    const std::string& key) const {

    const auto entry = entries_.find(key);

    if (entry == entries_.end()) {
        return std::nullopt;
    }

    return entry->second;
}

bool KeyValueStore::remove(const std::string& key) {
    return entries_.erase(key) != 0;
}

const std::unordered_map<std::string ,std::string>&
KeyValueStore::entries() const noexcept {
    return entries_;
}
