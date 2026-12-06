#include "parser.hpp"
#include "utils.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <print>
#include <queue>
#include <thread>

namespace fs = std::filesystem;

struct ParsedBatch {
    std::size_t fileIndex{0};
    std::size_t totalFiles{0};
    fs::path filePath;
    std::vector<KillEvent> events;
};

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::println(stderr, "Usage: {} <file1> [file2] ...", argv[0]);
        return 1;
    }
    std::vector<fs::path> paths;

    paths.reserve(static_cast<size_t>(argc - 1));
    for (int i = 1; i < argc; ++i) {
        paths.emplace_back(argv[i]);
    }

    std::mutex queMut;
    std::condition_variable queCv;
    std::queue<ParsedBatch> readyBatches;

    bool isWorkerDone{false};
    std::atomic<bool> cancelRequested{false};

    std::thread worker([&]() {
        parseLogFileStream(
            paths,
            [&](std::size_t idx,
                std::size_t total,
                const fs::path& p,
                std::vector<KillEvent>&& fileEvents) {
                {
                    std::lock_guard lock(queMut);
                    readyBatches.push(
                        ParsedBatch{idx, total, p, std::move(fileEvents)});
                }
                queCv.notify_one();
            },
            &cancelRequested);

        {
            std::lock_guard lock(queMut);
            isWorkerDone = true;
        }
        queCv.notify_one();
    });
    std::vector<KillEvent> allEvents;
    std::size_t totalKills = 0;

    while (true) {
        std::unique_lock lock(queMut);

        queCv.wait(lock,
                   [&]() { return !readyBatches.empty() || isWorkerDone; });

        while (!readyBatches.empty()) {
            ParsedBatch batch = std::move(readyBatches.front());
            readyBatches.pop();
            lock.unlock();

            totalKills += batch.events.size();
            std::println("[{}/{}] {}: +{} events (total: {})",
                         batch.fileIndex + 1,
                         batch.totalFiles,
                         batch.filePath.filename().string(),
                         batch.events.size(),
                         totalKills);

            allEvents.insert(allEvents.end(),
                             std::make_move_iterator(batch.events.begin()),
                             std::make_move_iterator(batch.events.end()));

            lock.lock();
        }
        if (isWorkerDone) {
            break;
        }
    }
    worker.join();

    auto mobStats = sortByMob(allEvents, SortBy::ExpDesc);

    std::size_t totalKillsAll{0};
    std::size_t totalExpAll{0};

    for (const auto& ms : mobStats) {
        totalKillsAll += ms.totalKills;
        totalExpAll += ms.totalExp;
        std::println("{:<25} | kills: {:>4} | exp: {}",
                     ms.mobName,
                     ms.totalKills,
                     ms.totalExp);
    }

    std::println("===");
    std::println("Total kills: {} | total exp: {}", totalKillsAll, totalExpAll);
    return 0;
}

// TODO: separete parser and sort.