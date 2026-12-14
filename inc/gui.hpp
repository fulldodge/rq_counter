#pragma once

#include "parser.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

struct ParsedBatch {
    std::size_t fileIndex{0};
    std::size_t totalFiles{0};
    std::filesystem::path filePath;
    std::vector<KillEvent> events;
    std::vector<DamageEvent> damageEvents;
};

struct DpsFightSummary {
    std::string timeLabel;
    std::uint64_t totalDamage{0};
    std::uint32_t durationSec{1};
    std::uint64_t dps{0};
    std::uint64_t maxHit{0};
    bool isToday{false};
};

struct DpsTargetGroup {
    std::string targetName;
    std::vector<DpsFightSummary> fights;
};

enum class GuiSortColumn {
    MobName,
    Kills,
    TotalExp,
    AvgExp
};

namespace fs = std::filesystem;

class AppGui {
public:
    explicit AppGui(std::vector<fs::path> initialPaths = {});
    ~AppGui();

    AppGui(const AppGui&) = delete;
    AppGui& operator=(const AppGui&) = delete;
    AppGui(AppGui&&) = delete;
    AppGui& operator=(AppGui&&) = delete;

    void renderFrame();
    void pollWorkerBatches();
    void startParsing(const std::vector<fs::path>& paths);
    void cancelParsing();
    void setFilePaths(const std::vector<fs::path>& paths);
    void sortMobStats();
    bool isParsing() const noexcept;
    bool hasPendingUpdates() const;

private:
    void renderKillsTab();
    void renderDpsTab();
    void rebuildStats();
    void rebuildDpsStats();

    GuiSortColumn _sortColumn{GuiSortColumn::Kills};
    bool _sortAscending{false};
    bool _dialogOpen{false};

    std::vector<fs::path> _filePaths;
    char _pathInputBuf[512]{};

    bool _useTimeFilter{false};
    int _fromMonth{12}, _fromDay{3}, _fromHour{0}, _fromMin{0};
    int _toMonth{12}, _toDay{3}, _toHour{23}, _toMin{59};

    std::vector<KillEvent> _allEvents;
    std::vector<MobStats> _mobStats;
    std::size_t _totalKills{0};
    std::uint64_t _totalExp{0};

    std::vector<DamageEvent> _allDamageEvents;
    std::vector<DpsTargetGroup> _dpsTargets;
    bool _dpsTodayOnly{false};
    std::size_t _selectedDpsTargetIdx{0};
    std::size_t _selectedDpsFightIdx{0};

    std::atomic<bool> _isParsing{false};
    std::atomic<bool> _cancelRequested{false};
    std::size_t _filesDone{0};
    std::size_t _filesTotal{0};

    mutable std::mutex _queMut;
    std::queue<ParsedBatch> _batchQueue;
    std::thread _workerThread;
};