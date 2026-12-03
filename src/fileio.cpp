#include "fileio.hpp"

namespace fsys = std::filesystem;

std::optional<std::string> readFileBinary(const fsys::path& path) {
    std::error_code errc;
    const auto size = fsys::file_size(path, errc);
    if (errc) {
        std::println("error: {}", errc.message());
        return std::nullopt;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::println("cant open file");
        return std::nullopt;
    }
    std::string data(size, '\0');

    if (size > 0 && !in.read(data.data(), static_cast<std::streamsize>(size))) {
        std::println("error read file");
        return std::nullopt;
    }

    return data;
}