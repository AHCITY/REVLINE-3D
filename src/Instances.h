#pragma once

#include <cstddef>
#include <memory>

namespace median {
struct Ultra;

// A cache slot has exactly the lifetime of its matching 80 m display list.
// Multiple cameras can queue the same slot without touching instance data.
class Instances {
public:
    struct Stats {
        bool active{};
        unsigned draws{}, culled{}, submitted{}, triangles{}, uploads{};
        std::size_t residentBytes{};
    } stats;

    Instances();
    ~Instances();
    Instances(const Instances&)=delete;
    Instances& operator=(const Instances&)=delete;
    void beginFrame(bool enable);
    void beginPass();
    void queue(std::size_t slot,float x,float z);
    void draw(Ultra& ultra,float tanX,float tanY,float distance);
    void capture(std::size_t slot,bool coarse);
    bool upload(std::size_t slot);
    bool resident(std::size_t slot)const;
    void release();
private:
    struct Backend;
    std::unique_ptr<Backend> gpu;
};
}
