#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

struct LogTimestamp {
    std::uint16_t year{0};
    std::uint8_t month{0};
    std::uint8_t day{0};
    std::uint8_t hour{0};
    std::uint8_t minute{0};
    std::uint8_t second{0};
};

struct KillEvent {
    LogTimestamp timestamp{};
    std::string mobName;
    std::uint64_t exp;
};

std::vector<KillEvent> parseAllLogKills(std::string_view str);
std::optional<LogTimestamp> parseTimestamp(std::string_view timestamp);
std::optional<std::string> extractMobName(std::string_view timestamp);
std::uint64_t extractExp(std::string_view afterKill);