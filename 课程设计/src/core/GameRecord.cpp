#include "GameRecord.h"
#include <ctime>
#include <filesystem>
#include <sstream>
#include <system_error>

namespace {
std::string localStamp(const char* format) {
    std::time_t now=std::time(nullptr);
    std::tm local{};
    if(const std::tm* p=std::localtime(&now)) local=*p;
    char buffer[32]{};
    std::strftime(buffer,sizeof(buffer),format,&local);
    return buffer;
}
}

void GameRecordWriter::begin(const std::filesystem::path& directory,const std::string& meta) {
    if(out_.is_open()) out_.close();
    directory_=directory; meta_=meta; path_.clear();
    seq_=0; active_=true; failed_=directory.empty();
}

bool GameRecordWriter::ensureOpen() {
    if(!active_ || failed_) return false;
    if(out_.is_open()) return true;
    namespace fs=std::filesystem;
    std::error_code ec;
    fs::create_directories(directory_,ec);
    if(ec) { failed_=true; return false; }
    const auto stamp=localStamp("%Y%m%d-%H%M%S");
    fs::path candidate;
    for(int i=0;i<1000;++i) {
        candidate=directory_/(stamp+(i?"-"+std::to_string(i):"")+".txt");
        const bool taken=fs::exists(candidate,ec);
        if(ec || (taken && i==999)) { failed_=true; return false; }
        if(!taken) break;
    }
    out_.open(candidate,std::ios::out|std::ios::trunc);
    if(!out_) { failed_=true; return false; }
    path_=candidate;
    writeLine("gomoku-record 1");
    writeLine("meta "+(meta_.empty()?std::string():meta_+" ")+"started="+localStamp("%Y-%m-%dT%H:%M:%S"));
    return !failed_;
}

void GameRecordWriter::writeLine(const std::string& line) {
    out_<<line<<'\n';
    out_.flush();
    if(!out_) failed_=true;
}

void GameRecordWriter::addMove(int ply,const RecordMove& m) {
    if(!ensureOpen()) return;
    std::ostringstream line;
    line<<"move "<<++seq_<<' '<<ply<<' '<<m.point.x<<' '<<m.point.y<<' '<<(m.color==Stone::Black?'B':'W')<<' '
        <<m.source<<' '<<m.elapsedMs<<' '<<m.depth<<' '<<m.nodes<<' '<<m.score<<' '<<m.reason<<' '<<m.status;
    writeLine(line.str());
}

void GameRecordWriter::addUndo(int count) {
    if(count<1 || !ensureOpen()) return;
    writeLine("undo "+std::to_string(++seq_)+" "+std::to_string(count));
}

void GameRecordWriter::addBudgetChange(int ms) {
    if(ms<=0 || !ensureOpen()) return;
    writeLine("budget "+std::to_string(++seq_)+" "+std::to_string(ms));
}

void GameRecordWriter::finish(const char* reason) {
    if(out_.is_open()) {
        if(reason && *reason && !failed_) writeLine("end "+std::to_string(++seq_)+" "+reason);
        out_.close();
    }
    active_=false;
}
