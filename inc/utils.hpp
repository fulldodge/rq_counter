#pragma once

#include "parser.hpp"

#include <vector>

enum class SortBy {
    ExpDesc,
    KillsDesc,
    NameAsc
};

struct MobStats {
    std::string mobName;
    std::size_t totalKills{0};
    std::uint64_t totalExp{0};
};

std::vector<KillEvent> filterKillsByRange(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to);

void sortKillsByTimestamp(std::vector<KillEvent>& events);

std::vector<KillEvent> filterAndSortKills(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to);

std::vector<KillEvent> removeDuplicateKills(
    const std::vector<KillEvent>& events);
std::vector<MobStats> sortByMob(const std::vector<KillEvent>& events,
                                SortBy sortBy = SortBy::KillsDesc);