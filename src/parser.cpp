#include "parser.hpp"

void parseTimestamp(std::string_view timestamp) {
    std::println("{}", timestamp);
}

std::vector<KillEvent> parseAllLogKills(std::string_view logContent) {
    size_t pos = 0;
    while (true) {
        auto trPos = logContent.find("<TR", pos);
        if (trPos == std::string::npos) {
            break;
        }
        auto nextTrPos = logContent.find("<TR", trPos + 3);

        auto recordEnd =
            (nextTrPos == std::string::npos) ? logContent.size() : nextTrPos;

        std::string_view record = logContent.substr(trPos, recordEnd - trPos);

        auto keyPos = record.find("title='");
        if (keyPos != std::string::npos) {
            auto startDate = keyPos + 7;  // title='.size() == 7
            if (startDate < record.size()) {
                auto endDate = record.find('\'', startDate);
                if (endDate == std::string::npos) {
                    pos = recordEnd;
                    continue;
                }
                auto timestamp = record.substr(startDate, endDate - startDate);
                parseTimestamp(timestamp);
            }
        }
        pos = recordEnd;
    }

    return std::vector<KillEvent>();
}
// <TR style='color:#4A92D3' valign=top title='12/2 13:17:03'><TD
// colspan=2>Двухцветный Кожан погибает.