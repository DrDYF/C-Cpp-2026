#include "NativeEngine.h"
#include <algorithm>
#include <charconv>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
using Clock=std::chrono::steady_clock;
struct Interrupted {};
struct Handle {
    HANDLE value=nullptr;
    ~Handle() { if(value && value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle()=default;
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
};

void require(BOOL success,const char* text) {
    if(!success) {
        const DWORD error=GetLastError();
        throw std::runtime_error(std::string(text)+" (Win32 "+std::to_string(error)+")");
    }
}

class StartupAttributes {
public:
    StartupAttributes() {
        SIZE_T size=0;
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        require(size!=0,"AI startup attribute size failed");
        storage_.resize(size);
        auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        require(InitializeProcThreadAttributeList(list,1,0,&size),"AI startup attributes failed");
        list_=list;
    }
    ~StartupAttributes() { DeleteProcThreadAttributeList(list_); }
    StartupAttributes(const StartupAttributes&)=delete;
    StartupAttributes& operator=(const StartupAttributes&)=delete;
    LPPROC_THREAD_ATTRIBUTE_LIST get() const { return list_; }
private:
    std::vector<unsigned char> storage_;
    LPPROC_THREAD_ATTRIBUTE_LIST list_=nullptr;
};

void check(Clock::time_point deadline,const std::atomic<bool>* cancel,const char* timeout) {
    if(cancel && cancel->load()) throw Interrupted{};
    if(Clock::now()>=deadline) throw std::runtime_error(timeout);
}

constexpr std::string_view resultPrefix="MESSAGE local ";
constexpr std::string_view rootPrefix="MESSAGE root ";
constexpr char initializationTimeout[]="AI initialization deadline exceeded";
constexpr char searchTimeout[]="AI search deadline exceeded";

void statistics(const std::string& line,SearchResult& result) {
    std::istringstream fields(line.substr(resultPrefix.size()));
    std::string reason;
    if(!(fields>>result.depth>>result.nodes>>result.elapsedMs>>reason>>result.score>>result.provenPlies)
       || !(fields>>std::ws).eof())
        throw std::runtime_error("Invalid neural-defense statistics");

    for(auto r:{SearchReason::Normal,SearchReason::Opening,SearchReason::ImmediateWin,
                SearchReason::ForcedDefense,SearchReason::MultipleThreatLoss,SearchReason::Fallback,
                SearchReason::VCFProof,SearchReason::ThreatProof}) {
        if(reason==searchReasonName(r)) {
            result.reason=r;
            return;
        }
    }
    throw std::runtime_error("Unknown neural-defense search reason");
}

struct RootProgressReader {
    const std::function<void(Point,int)>& progress;
    int depth=0;
    bool cleared=false;

    void read(const Board& board,const std::string& line) {
        std::istringstream fields(line.substr(rootPrefix.size()));
        Point p;
        int newDepth=0;
        if(!(fields>>p.x>>p.y>>newDepth) || !(fields>>std::ws).eof() || newDepth<depth || newDepth>60 ||
           (p.isValid() ? board.at(p)!=Stone::Empty : p!=Point{}))
            throw std::runtime_error("Invalid neural-defense root progress");
        depth=newDepth;
        cleared=!p.isValid();
        if(progress) progress(p,depth);
    }

    ~RootProgressReader() {

        if(progress && !cleared) {
            try { progress({},depth); } catch(...) {}
        }
    }
};
}

struct NativeEngine::Process {
    Handle process,input,output,job;
    std::string buffer;

    bool running() const { return process.value && WaitForSingleObject(process.value,0)==WAIT_TIMEOUT; }

    ~Process() {

        if(running()) TerminateProcess(process.value,1);
    }

    void start(const std::filesystem::path& directory) {
        const auto exe=directory/"gobang_search_worker.exe";
        Handle childInput,childOutput;
        SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
        require(CreatePipe(&childInput.value,&input.value,&security,65536),"AI input pipe failed");
        require(CreatePipe(&output.value,&childOutput.value,&security,65536),"AI output pipe failed");
        require(SetHandleInformation(input.value,HANDLE_FLAG_INHERIT,0),"AI input handle failed");
        require(SetHandleInformation(output.value,HANDLE_FLAG_INHERIT,0),"AI output handle failed");

        job.value=CreateJobObjectW(nullptr,nullptr);
        require(job.value!=nullptr,"AI process job failed");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        require(SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limit,sizeof(limit)),
                "AI process job setup failed");


        HANDLE inherited[]{childInput.value,childOutput.value};
        StartupAttributes attributes;
        require(UpdateProcThreadAttribute(attributes.get(),0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          inherited,sizeof(inherited),nullptr,nullptr),
                "AI pipe inheritance setup failed");
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb=sizeof(startup);
        startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput=childInput.value;
        startup.StartupInfo.hStdOutput=childOutput.value;
        startup.StartupInfo.hStdError=childOutput.value;
        startup.lpAttributeList=attributes.get();


        std::wstring command=L"\""+exe.wstring()+L"\"";
        PROCESS_INFORMATION info{};
        require(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,
                               EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW|CREATE_SUSPENDED,
                               nullptr,directory.c_str(),&startup.StartupInfo,&info),"Cannot start native AI");
        process.value=info.hProcess;
        Handle thread;
        thread.value=info.hThread;
        require(AssignProcessToJobObject(job.value,process.value),"Cannot attach native AI to job");
        require(ResumeThread(thread.value)!=DWORD(-1),"Cannot resume native AI");
    }

    void send(const std::string& text) {
        DWORD written=0;
        require(WriteFile(input.value,text.data(),static_cast<DWORD>(text.size()),&written,nullptr),
                "AI command failed");
        if(written!=text.size()) throw std::runtime_error("Incomplete AI command");
    }

    std::string line(Clock::time_point deadline,const std::atomic<bool>* cancel,const char* timeout) {
        for(;;) {
            check(deadline,cancel,timeout);
            const auto end=buffer.find('\n');
            if(end!=std::string::npos) {
                auto text=buffer.substr(0,end);
                buffer.erase(0,end+1);
                if(!text.empty() && text.back()=='\r') text.pop_back();
                return text;
            }
            DWORD available=0;
            require(PeekNamedPipe(output.value,nullptr,0,nullptr,&available,nullptr),"AI process closed");
            if(available) {
                char chunk[4096];
                DWORD count=0;
                require(ReadFile(output.value,chunk,std::min<DWORD>(available,sizeof(chunk)),&count,nullptr),
                        "AI response failed");
                if(!count) throw std::runtime_error("AI process closed");
                buffer.append(chunk,count);
                if(buffer.size()>1024*1024) throw std::runtime_error("AI response too long");
            } else std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
};

NativeEngine::NativeEngine(std::filesystem::path workerDirectory)
    : workerDirectory_(std::filesystem::absolute(workerDirectory)) {}
NativeEngine::~NativeEngine()=default;

void NativeEngine::ensureReady(Clock::time_point deadline,const std::atomic<bool>* cancel) {
    check(deadline,cancel,initializationTimeout);
    if(process_ && process_->running()) return;
    process_.reset();
    previous_.clear();
    auto candidate=std::make_unique<Process>();
    candidate->start(workerDirectory_);
    candidate->send("START 15\n");
    for(;;) {
        const auto reply=candidate->line(deadline,cancel,initializationTimeout);
        if(reply=="OK") break;
        if(reply.rfind("MESSAGE",0)!=0)
            throw std::runtime_error("AI initialization failed: "+reply);
    }
    candidate->send("INFO rule 0\nINFO thread_num 1\n");
    check(deadline,cancel,initializationTimeout);
    process_=std::move(candidate);
}

bool NativeEngine::prepare(const std::atomic<bool>* cancel) {
    try {
        ensureReady(Clock::now()+std::chrono::seconds(30),cancel);
        return true;
    } catch(const Interrupted&) {
        process_.reset();
        return false;
    }
}

SearchResult NativeEngine::think(const Board& board,int budgetMs,const std::atomic<bool>* cancel,
                                 const std::function<void(Point,int)>& progress) {
    RootProgressReader rootProgress{progress};
    SearchResult result;
    if(budgetMs<=0) throw std::invalid_argument("AI think budget must be positive");
    const auto deadline=Clock::now()+std::chrono::milliseconds(budgetMs);
    const auto& history=board.getHistory();
    if(board.checkWin()!=Stone::Empty || history.size()==BoardConst::SIZE*BoardConst::SIZE) {
        result.status=SearchStatus::Terminal;
        return result;
    }
    try {
        check(deadline,cancel,searchTimeout);

        if(process_ && !previous_.empty() && (history.size()!=previous_.size()+1 ||
            !std::equal(previous_.begin(),previous_.end(),history.begin()))) process_.reset();
        ensureReady(deadline,cancel);

        std::ostringstream command;
        command<<"INFO ui_root_progress "<<(progress?1:0)<<'\n';
        if(history.empty()) command<<"BEGIN\n";
        else {
            command<<"BOARD\n";
            for(std::size_t i=0;i<history.size();++i)
                command<<history[i].x<<','<<history[i].y<<','<<(i%2==history.size()%2?1:2)<<'\n';
            command<<"DONE\n";
        }
        check(deadline,cancel,searchTimeout);
        // 为子进程回包留余量，宿主仍按整手预算截止。
        const auto remaining=std::chrono::ceil<std::chrono::milliseconds>(deadline-Clock::now()).count();
        const auto reserve=std::min<long long>(750,budgetMs/10);
        const auto request=std::max<long long>(1,remaining-reserve);
        process_->send("INFO timeout_turn "+std::to_string(request)+'\n'+command.str());

        bool receivedStats=false;
        for(;;) {
            const auto reply=process_->line(deadline,cancel,searchTimeout);
            if(reply.compare(0,rootPrefix.size(),rootPrefix)==0) {
                rootProgress.read(board,reply);
                continue;
            }
            if(reply.compare(0,resultPrefix.size(),resultPrefix)==0) {
                statistics(reply,result);
                receivedStats=true;
                continue;
            }
            if(reply.rfind("MESSAGE",0)==0) continue;

            const auto comma=reply.find(',');
            if(comma==std::string::npos) throw std::runtime_error("AI response: "+reply);
            int x=-1,y=-1;
            const auto a=std::from_chars(reply.data(),reply.data()+comma,x);
            const auto b=std::from_chars(reply.data()+comma+1,reply.data()+reply.size(),y);
            const Point p(x,y);
            if(a.ec!=std::errc{} || a.ptr!=reply.data()+comma || b.ec!=std::errc{} ||
               b.ptr!=reply.data()+reply.size() || !p.isValid() || board.at(p)!=Stone::Empty)
                throw std::runtime_error("AI returned an illegal move");
            if(!receivedStats) throw std::runtime_error("Missing neural-defense statistics");
            check(deadline,cancel,searchTimeout);
            result.move=p;
            result.status=SearchStatus::Move;
            previous_=history;
            previous_.push_back(p);
            return result;
        }
    } catch(const Interrupted&) {
        process_.reset();
        result.status=SearchStatus::Cancelled;
        return result;
    } catch(...) {
        process_.reset();
        throw;
    }
}
