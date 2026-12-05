#include "parser.hpp"

namespace {
constexpr std::string_view kTrOpen = "<TR";
constexpr std::string_view kTitleAttr = "title='";
constexpr std::string_view kKillMarker = " погибает.";
};  // namespace

std::vector<KillEvent> parseAllLogKills(std::string_view logContent) {
    std::vector<KillEvent> events;
    size_t pos = 0;
    while (true) {
        const auto trPos = logContent.find(kTrOpen, pos);
        if (trPos == std::string_view::npos) {
            break;
        }
        auto nextTrPos = logContent.find(kTrOpen, trPos + kTrOpen.size());

        auto recordEnd =
            (nextTrPos == std::string::npos) ? logContent.size() : nextTrPos;

        const std::string_view record =
            logContent.substr(trPos, recordEnd - trPos);
        pos = recordEnd;

        // parsing time from title='...'
        const auto keyPos = record.find(kTitleAttr);
        if (keyPos == std::string_view::npos) {
            continue;
        }

        const size_t startDate = keyPos + kTitleAttr.size();
        const auto endDate = record.find('\'', startDate);
        if (endDate == std::string::npos) {
            continue;
        }

        const std::string_view rTimestamp =
            record.substr(startDate, endDate - startDate);
        auto ts = parseTimestamp(rTimestamp);
        if (!ts) {
            continue;
        }

        // search for death marker
        const auto killPos = record.find(kKillMarker, endDate);
        if (killPos == std::string_view::npos) {
            continue;
        }

        const auto nameStart = record.rfind('>', killPos);
        if (nameStart == std::string::npos || nameStart + 1 > killPos) {
            continue;
        }
        const std::string_view rMobName =
            record.substr(nameStart + 1, killPos - (nameStart + 1));

        // mobname
        if (auto localMobName = extractMobName(rMobName)) {
            KillEvent event;
            event.timestamp = *ts;
            event.mobName = std::move(*localMobName);

            const auto pKillStart = killPos + kKillMarker.size();
            const std::string_view afterKill =
                (pKillStart < record.size() ? record.substr(pKillStart)
                                            : std::string_view{});
            event.exp = extractExp(afterKill);
            events.push_back(std::move(event));
        }
    }

    return events;
}

std::optional<LogTimestamp> parseTimestamp(std::string_view timestamp) {
    LogTimestamp ts{};

    const char* ptr = timestamp.data();
    const char* last = timestamp.data() + timestamp.size();

    auto parseField = [&](auto& field,
                          int minVal,
                          int maxVal,
                          char expectedSep = '\0') -> bool {
        int value{0};
        auto [nextPtr, ec] = std::from_chars(ptr, last, value);
        if (ec != std::errc{} || value < minVal || value > maxVal) {
            return false;
        }
        ptr = nextPtr;

        if (expectedSep != '\0') {
            if (ptr == last || *ptr != expectedSep) {
                return false;
            }
            ++ptr;
        }
        field = static_cast<std::decay_t<decltype(field)>>(value);
        return true;
    };

    if (!parseField(ts.month, 1, 12, '/'))
        return std::nullopt;
    if (!parseField(ts.day, 1, 31, ' '))
        return std::nullopt;
    if (!parseField(ts.hour, 0, 23, ':'))
        return std::nullopt;
    if (!parseField(ts.minute, 0, 59, ':'))
        return std::nullopt;
    if (!parseField(ts.second, 0, 59))
        return std::nullopt;
    if (ptr != last) {
        return std::nullopt;
    }

    return ts;
}

// <TR style='color:#4A92D3' valign=top title='12/2 13:17:03'><TD
// colspan=2>Двухцветный Кожан погибает.

std::optional<std::string> extractMobName(std::string_view rMobName) {
    if (const auto tagPos = rMobName.rfind('<'); tagPos != std::string::npos) {
        rMobName.remove_prefix(tagPos + 1);
    }

    std::string mobName;
    mobName.reserve(rMobName.size());

    bool prevSpace{false};

    for (char ch : rMobName) {
        const bool inSpace =
            (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r');
        if (inSpace) {
            prevSpace = true;
            continue;
        }
        if (prevSpace && !mobName.empty()) {
            mobName.push_back(' ');
        }

        mobName.push_back(ch);
        prevSpace = false;
    }
    if (mobName.empty()) {
        return std::nullopt;
    }
    return mobName;
};

std::uint64_t extractExp(std::string_view afterKill) {
    const char* ptr = afterKill.data();
    const char* last = ptr + afterKill.size();

    while (ptr < last && (*ptr < '0' || *ptr > '9')) {
        ++ptr;
    }

    if (ptr == last) {
        return 0;
    }

    std::uint64_t totalExp{0};

    auto [nextPtr, ec] = std::from_chars(ptr, last, totalExp);
    if (ec != std::errc{}) {
        return 0;
    }

    return totalExp;
}