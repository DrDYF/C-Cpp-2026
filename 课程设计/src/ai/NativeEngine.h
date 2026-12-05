#pragma once
#include "ai/Search/Search.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

class NativeEngine {
public:
    explicit NativeEngine(std::filesystem::path workerDirectory);
    ~NativeEngine();
    NativeEngine(const NativeEngine&)=delete;
    NativeEngine& operator=(const NativeEngine&)=delete;


    bool prepare(const std::atomic<bool>* cancel);
    SearchResult think(const Board&,int budgetMs,const std::atomic<bool>* cancel,
                       const std::function<void(Point,int)>& progress={});
private:
    struct Process;
    void ensureReady(std::chrono::steady_clock::time_point deadline,const std::atomic<bool>* cancel);
    std::filesystem::path workerDirectory_;
    std::unique_ptr<Process> process_;
    std::vector<Point> previous_;
};
