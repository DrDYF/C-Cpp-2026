#pragma once
#include "Types.h"
#include <filesystem>
#include <fstream>
#include <string>










struct RecordMove {
    Point point;
    Stone color=Stone::Empty;
    std::string source="human";
    long long elapsedMs=0;
    int depth=0;
    long long nodes=0;
    int score=0;
    std::string reason="none", status="none";
};
class GameRecordWriter {
public:

    void begin(const std::filesystem::path& directory,const std::string& meta);
    void addMove(int ply,const RecordMove& move);
    void addUndo(int count);
    void addBudgetChange(int ms);

    void finish(const char* reason);
    bool failed() const { return failed_; }
    const std::filesystem::path& path() const { return path_; }
private:
    bool ensureOpen();
    void writeLine(const std::string& line);
    std::filesystem::path directory_, path_;
    std::string meta_;
    std::ofstream out_;
    int seq_=0;
    bool active_=false, failed_=false;
};
