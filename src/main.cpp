#include "fileio.hpp"
#include "parser.hpp"

#include <filesystem>
#include <print>

int main() {
    const std::filesystem::path logPath = "exp (2026.12).htm";
    auto content = readFileBinary(logPath);
    if (!content) {
        std::println("cant read file");
        return 1;
    }

    auto events = parseAllLogKills(*content);
    std::println("found matches: {}", events.size());
    return 0;
}