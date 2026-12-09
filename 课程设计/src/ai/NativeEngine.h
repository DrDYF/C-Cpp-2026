#pragma once
#include "ai/Search/Search.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

enum class EngineModel { AlertEinstein, Rapfi };

class NativeEngine {
public:
    explicit NativeEngine(std::filesystem::path workerDirectory,EngineModel model);
    ~NativeEngine();
    NativeEngine(const NativeEngine&)=delete;
    NativeEngine& operator=(const NativeEngine&)=delete;


    bool prepare(const std::atomic<bool>* cancel);
    EngineModel model() const { return model_; }
    SearchResult think(const Board&,int budgetMs,const std::atomic<bool>* cancel,
                       const std::function<void(Point,int)>& progress={});
private:
    struct Process;
    void ensureReady(std::chrono::steady_clock::time_point deadline,const std::atomic<bool>* cancel);
    SearchResult thinkRapfi(const Board&,long long budgetMs,std::chrono::steady_clock::time_point deadline,
                            const std::atomic<bool>* cancel);
    std::filesystem::path workerDirectory_;
    const EngineModel model_;
    std::unique_ptr<Process> process_;
    std::vector<Point> previous_;
};
