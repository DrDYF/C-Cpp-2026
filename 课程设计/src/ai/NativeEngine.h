#pragma once
#include "ai/Search/Search.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

enum class EngineModel { AlertEinstein, Rapfi };

struct EngineResult {
    SearchResult search;
    std::optional<int> winEstimate;
};

class NativeEngine {
public:
    using Progress=std::function<void(Point,int,std::optional<int>)>;
    explicit NativeEngine(std::filesystem::path workerDirectory,EngineModel model);
    ~NativeEngine();
    NativeEngine(const NativeEngine&)=delete;
    NativeEngine& operator=(const NativeEngine&)=delete;


    bool prepare(const std::atomic<bool>* cancel);
    EngineModel model() const { return model_; }
    EngineResult think(const Board&,int budgetMs,const std::atomic<bool>* cancel,const Progress& progress={});
private:
    struct Process;
    void ensureReady(std::chrono::steady_clock::time_point deadline,const std::atomic<bool>* cancel);
    EngineResult thinkRapfi(const Board&,long long budgetMs,std::chrono::steady_clock::time_point deadline,
                           const std::atomic<bool>* cancel,const Progress& progress);
    std::filesystem::path workerDirectory_;
    const EngineModel model_;
    std::unique_ptr<Process> process_;
    std::vector<Point> previous_;
};
