#pragma once
#include <memory>

namespace median {
struct RoadView;
class WorldRenderer;

// GPU resources are local to one GL context. Each viewport is fully resolved
// before the next is rendered. No image history is shared between eyes.
struct Graphics {
    static constexpr int minimum(unsigned i) { return i==0||i==2||i==5?2:3; }
    struct Backend;
    std::unique_ptr<Backend> gpu;
    struct Stats {
        bool planar{},bloom{},volume{},grade{};
        unsigned reflectedCars{},lights{};
        int w{},h{};
    } stats;
    Graphics();
    ~Graphics();
    void begin(const RoadView&,int w,int h);
    void release();
};
}
