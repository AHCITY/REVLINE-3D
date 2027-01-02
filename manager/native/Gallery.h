#pragma once
#include "Library.h"
#include <atomic>
#include <condition_variable>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
namespace manager {
struct Image {
    int width=0,height=0;
    std::vector<unsigned char> rgba;
};
Image decode(const unsigned char* bytes,size_t count,int maxEdge);
Image renderDraft(const Library&,const fs::path& root,const std::string& id,const std::string& view,const std::function<bool()>& cancelled);
Image preview(const Library&,const std::string& id,int page,const std::function<bool()>& cancelled,bool artOnly=false);
struct Result {
    std::string key;
    Image image;
    std::string error;
};
// One decoder / hidden game at a time. Only the main thread owns OpenGL textures.
class Gallery {
    struct Job {
        unsigned generation;
        std::shared_ptr<const Library> library;
        std::string key,id;
        int page;
        std::chrono::steady_clock::time_point ready;
        bool background;
    };
    std::mutex mutex;
    std::condition_variable cv;
    std::shared_ptr<const Library> snapshot;
    std::deque<Job> jobs;
    std::deque<Result> results;
    std::atomic<unsigned> generation{0};
    std::atomic<bool> discard{false};
    std::string activeKey;
    int activePage=-1;
    bool stop=false;
    std::thread worker;
    void run();
public:
    Gallery();
    ~Gallery();
    void reset(const Library&);
    void request(const std::string& key,const std::string& id,int page,bool background=false);
    void retain(const std::set<std::string>& visible,const std::set<std::string>& warm={});
    std::deque<Result> consume();
};
} // namespace manager
