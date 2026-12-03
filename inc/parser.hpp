#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <print>
#include <string>
#include <string_view>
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
void parseTimestamp(std::string_view str);