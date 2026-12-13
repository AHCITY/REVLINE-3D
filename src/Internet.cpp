#include "Link.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <chrono>
#include <deque>
#include <string_view>
#include <mutex>
#include <thread>
#include <vector>

namespace median {
namespace {
struct Handle {
    HANDLE h=nullptr;
    Handle()=default;
    Handle(const Handle&)=delete;
    void reset() { if (h && h!=INVALID_HANDLE_VALUE) CloseHandle(h); h=nullptr; }
    ~Handle(){reset();}
};
struct Pipe {
    Handle reader,writer;
    bool init(bool write) {
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        return CreatePipe(&reader.h,&writer.h,&sa,65536) &&
            SetHandleInformation(write?writer.h:reader.h,HANDLE_FLAG_INHERIT,0);
    }
};

// Blocking writes stay off the game thread. Reads only drain available bytes.
class Online final : public Link {
    Pipe input,output;
    Handle process;
    std::thread writer;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::string> pending;
    bool quitting=false,stopped=false;
    mutable std::string progress="Starting online service",partial;
    mutable std::deque<std::pair<uint64_t,std::string>> inbox;
    ULONGLONG start=GetTickCount64();
    mutable bool ready=false;
    static int nibble(char c) {
        if (c>='0'&&c<='9') return c-'0';
        if (c>='a'&&c<='f') return 10+c-'a';
        return -1;
    }
    void parse(std::string_view s) const {
        if (s.empty()) return;
        if (s.front()=='=' && s.size()<120) {
            progress=s.substr(1);
            ready=true;
            return;
        }
        auto pos=s.find(' ');
        if (s.front()!='<'||pos<2||pos>11) return;
        uint64_t id{};
        auto n=std::from_chars(s.data()+1,s.data()+pos,id);
        if (n.ec!=std::errc{}||n.ptr!=s.data()+pos||!id) return;
        s.remove_prefix(pos+1);
        if (s.empty()||s.size()>2800||s.size()%2) return;
        std::string packet(s.size()/2,'\0');
        for (size_t i=0;i<packet.size();++i) {
            int a=nibble(s[i*2]),b=nibble(s[i*2+1]);
            if (a<0||b<0) return;
            packet[i]=static_cast<char>(a*16+b);
        }
        if (inbox.size()>=96) inbox.pop_front();
        inbox.emplace_back(id,std::move(packet));
    }
    void poll() const {
        if (!process.h || (!progress.empty()&&progress.front()=='!')) return;
        char buffer[8192];
        for (int i=0;i<8;++i) {
            DWORD available{},read{};
            if (!PeekNamedPipe(output.reader.h,nullptr,0,nullptr,&available,nullptr)||!available) break;
            if (!ReadFile(output.reader.h,buffer,std::min<DWORD>(available,sizeof(buffer)),&read,nullptr)||!read) break;
            partial.append(buffer,read);
            size_t offset=0;
            for (;;) {
                auto end=partial.find('\n',offset);
                if(end==std::string::npos) break;
                auto line=std::string_view(partial).substr(offset,end-offset);
                if (!line.empty() && line.back()=='\r') line.remove_suffix(1);
                parse(line);
                offset=end+1;
            }
            partial.erase(0,offset);
            if (partial.size()>2820) partial.clear();
        }
        if (progress.empty()||progress.front()!='!') {
            if (WaitForSingleObject(process.h,0)!=WAIT_TIMEOUT) progress="!Online helper stopped";
            else if (!ready && GetTickCount64()-start>15000) progress="!Check WebView2 Runtime";
        }
    }
    void pump() {
        for (;;) {
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait(lock,[this]{return quitting||!pending.empty();});
            if (quitting&&pending.empty()) break;
            std::string line=std::move(pending.front());
            pending.pop_front();
            lock.unlock();
            DWORD written{};
            if (!WriteFile(input.writer.h,line.data(),DWORD(line.size()),&written,nullptr)||written!=line.size()) break;
        }
        input.writer.reset(); // EOF asks the helper to close after sending final packets.
        std::lock_guard<std::mutex> lock(mutex);
        stopped=true;
        wake.notify_one();
    }
    bool launch(bool host,std::string code) {
        if (code.empty()||code.size()>48||code.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-")!=std::string::npos) return false;
        for (char& c:code) if(c>='a'&&c<='z') c-=32;
        wchar_t path[32768];
        auto len=GetModuleFileNameW(nullptr,path,32768);
        if (!len||len>=32768) return false;
        std::wstring dir(path,len);
        dir.resize(dir.find_last_of(L"\\/")+1);
        dir+=L"online";
        auto exe=dir+L"\\RevlineLink.exe";
        auto command=L"\""+exe+(host?L"\" host ":L"\" join ")+std::wstring(code.begin(),code.end());
        if (!input.init(true)||!output.init(false)) return false;
        STARTUPINFOEXW info{};
        info.StartupInfo.cb=sizeof(info);
        info.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        info.StartupInfo.hStdInput=input.reader.h;
        info.StartupInfo.hStdOutput=info.StartupInfo.hStdError=output.writer.h;
        SIZE_T size{};
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        std::vector<unsigned char> storage(size);
        info.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(info.lpAttributeList,1,0,&size)) return false;
        HANDLE pipes[]{input.reader.h,output.writer.h};
        PROCESS_INFORMATION pi{};
        bool ok=UpdateProcThreadAttribute(info.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    pipes,sizeof(pipes),nullptr,nullptr) &&
            CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,
                           CREATE_NO_WINDOW|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT,
                           nullptr,dir.c_str(),&info.StartupInfo,&pi);
        DeleteProcThreadAttributeList(info.lpAttributeList);
        if (!ok) return false;
        process.h=pi.hProcess;
        input.reader.reset();
        output.writer.reset();
        auto resumed=ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        if (resumed==DWORD(-1)) return false;
        writer=std::thread([this]{pump();});
        return true;
    }
public:
    Online(bool host,const std::string& code) {
        if (!launch(host,code)) progress="!Check online game files";
    }
    ~Online() override {
        {
            std::lock_guard<std::mutex> lock(mutex);
            quitting=true;
        }
        wake.notify_one();
        if (writer.joinable()) {
            // Allow a final leave/close message to drain. Only abort a wedged helper.
            std::unique_lock<std::mutex> lock(mutex);
            if (!wake.wait_for(lock,std::chrono::milliseconds(40),[this]{return stopped;}))
                TerminateProcess(process.h,0);
            lock.unlock();
            writer.join();
        } else if (process.h) TerminateProcess(process.h,0);
    }
    std::string status() const override { poll(); return progress; }
    bool send(uint64_t address,const std::string& binary) override {
        if (!address||binary.empty()||binary.size()>1400||!progress.empty()) return false;
        constexpr char digits[]="0123456789abcdef";
        auto line=std::to_string(address)+" ";
        line.reserve(line.size()+binary.size()*2+1);
        for (unsigned char c:binary) { line+=digits[c>>4]; line+=digits[c&15]; }
        line+='\n';
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (pending.size()>=32) pending.pop_front();
            pending.emplace_back(std::move(line));
        }
        wake.notify_one();
        return true;
    }
    bool receive(uint64_t& address,std::string& binary) override {
        if (inbox.empty()) poll();
        if (inbox.empty()) return false;
        address=inbox.front().first;
        binary=std::move(inbox.front().second);
        inbox.pop_front();
        return true;
    }
};
}
std::unique_ptr<Link> internet(bool host,const std::string& code) {
    return std::make_unique<Online>(host,code);
}
}
