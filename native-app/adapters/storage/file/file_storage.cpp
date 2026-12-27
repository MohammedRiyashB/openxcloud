#include "adapters/storage/file/file_storage.hpp"

#include <fstream>
#include <iterator>

#include "adapters/storage/file/atomic_file.hpp"
#include "core/application/account_roster_policy.hpp"

namespace xs::storage {

std::string FileStorage::path_for(const std::string &key) const {
    if (!application::is_safe_relative_storage_key(key)) return {};
    return root_ + "/" + key;
}

Result<std::optional<std::string>> FileStorage::load(const std::string &key) {
    const std::string path = path_for(key);
    if (path.empty()) return Result<std::optional<std::string>>::failure({"storage.invalid_key", "storage.invalid_key"});
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::optional<std::string>{};
    std::string value((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return std::optional<std::string>{std::move(value)};
}

Result<void> FileStorage::save(const std::string &key, const std::string &value) {
    const std::string path = path_for(key);
    if (path.empty()) return Result<void>::failure({"storage.invalid_key", "storage.invalid_key"});
    try {
        atomic_write_file(path, value, 0600);
    } catch (...) {
        return Result<void>::failure({"storage.write_failed", "storage.write_failed"});
    }
    write_generation_.fetch_add(1, std::memory_order_release);
    return Result<void>{};
}

Result<void> FileStorage::remove(const std::string &key) {
    const std::string path = path_for(key);
    if (path.empty()) return Result<void>::failure({"storage.invalid_key", "storage.invalid_key"});
    if (!remove_file(path)) return Result<void>::failure({"storage.remove_failed", "storage.remove_failed"});
    write_generation_.fetch_add(1, std::memory_order_release);
    return Result<void>{};
}

std::string FileStorage::cache_path(const std::string &key) {
    if (!application::is_safe_relative_storage_key(key)) return {};
    return root_ + "/cache/" + key;
}

}  // namespace xs::storage
