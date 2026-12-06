#include "utils.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace {
std::string makeEventKey(const KillEvent& ev) {
    std::string key;
    key.reserve(32 + ev.mobName.size());
    key.append(reinterpret_cast<const char*>(&ev.timestamp.year),
               sizeof(ev.timestamp.year));
    key.push_back(static_cast<char>(ev.timestamp.month));
    key.push_back(static_cast<char>(ev.timestamp.day));
    key.push_back(static_cast<char>(ev.timestamp.hour));
    key.push_back(static_cast<char>(ev.timestamp.minute));
    key.push_back(static_cast<char>(ev.timestamp.second));
    key.append(reinterpret_cast<const char*>(&ev.exp), sizeof(ev.exp));
    key.append(ev.mobName);
    return key;
}
}  // namespace

std::vector<KillEvent> filterKillsByRange(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to) {
    std::vector<KillEvent> filtered;

    filtered.reserve(events.size());

    for (const auto& ev : events) {
        if (from <= ev.timestamp && ev.timestamp <= to) {
            filtered.push_back(ev);
        }
    }

    return filtered;
}

void sortKillsByTimestamp(std::vector<KillEvent>& events) {
    std::sort(events.begin(),
              events.end(),
              [](const KillEvent& a, const KillEvent& b) {
                  if (a.timestamp != b.timestamp) {
                      return a.timestamp < b.timestamp;
                  }
                  if (a.mobName != b.mobName) {
                      return a.mobName < b.mobName;
                  }
                  return a.exp < b.exp;
              });
}

std::vector<KillEvent> filterAndSortKills(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to) {
    auto result = filterKillsByRange(events, from, to);
    sortKillsByTimestamp(result);
    return result;
}

std::vector<KillEvent> removeDuplicateKills(
    const std::vector<KillEvent>& events) {
    std::vector<KillEvent> uniqueEvents;
    uniqueEvents.reserve(events.size());
    std::unordered_set<std::string> seen;
    seen.reserve(events.size());
    for (const auto& ev : events) {
        if (seen.insert(makeEventKey(ev)).second) {
            uniqueEvents.push_back(ev);
        }
    }
    return uniqueEvents;
}

std::vector<MobStats> sortByMob(const std::vector<KillEvent>& events,
                                SortBy sortBy) {
    std::unordered_map<std::string, MobStats> statsMap;
    statsMap.reserve(events.size());

    for (const auto& ev : events) {
        auto& st = statsMap[ev.mobName];
        if (st.mobName.empty()) {
            st.mobName = ev.mobName;
        }
        ++st.totalKills;
        st.totalExp += ev.exp;
    }
    std::vector<MobStats> result;
    result.reserve(statsMap.size());
    for (auto& [_, st] : statsMap) {
        result.push_back(std::move(st));
    }

    std::sort(result.begin(),
              result.end(),
              [sortBy](const MobStats& a, const MobStats& b) {
                  switch (sortBy) {
                      case SortBy::KillsDesc:
                          if (a.totalKills != b.totalKills)
                              return a.totalKills > b.totalKills;
                          if (a.totalExp != b.totalExp)
                              return a.totalExp > b.totalExp;
                          return a.mobName < b.mobName;

                      case SortBy::ExpDesc:
                          if (a.totalExp != b.totalExp)
                              return a.totalExp > b.totalExp;
                          if (a.totalKills != b.totalKills)
                              return a.totalKills > b.totalKills;
                          return a.mobName < b.mobName;

                      case SortBy::NameAsc:
                          return a.mobName < b.mobName;
                  }
                  return a.mobName < b.mobName;
              });
    return result;
}