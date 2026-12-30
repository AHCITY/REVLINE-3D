#include <cstdlib>
#include <cstddef>
// Limit decoder allocations including intermediate PNG inflation. Image
// dimensions alone cannot bound compressed input's temporary memory.
namespace {
struct alignas(std::max_align_t) DecodeBlock { size_t bytes; };
thread_local size_t decoding=0;
void releasePixels(void* data) {
    if(!data) return;
    auto* header=static_cast<DecodeBlock*>(data)-1;
    decoding-=header->bytes;
    std::free(header);
}
void* allocatePixels(void* data,size_t bytes) {
    constexpr size_t limit=224u*1024*1024;
    auto* header=data?static_cast<DecodeBlock*>(data)-1:nullptr;
    auto old=header?header->bytes:0;
    if(bytes>limit-(decoding-old)) return nullptr;
    auto* next=static_cast<DecodeBlock*>(std::realloc(header,sizeof(DecodeBlock)+bytes));
    if(!next) return nullptr;
    decoding=decoding-old+bytes;
    next->bytes=bytes;
    return next+1;
}
}
#define STBI_MALLOC(n) allocatePixels(nullptr,n)
#define STBI_FREE(p) releasePixels(p)
#define STBI_REALLOC(p,n) allocatePixels(p,n)
#define STBI_ONLY_PNG


#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
