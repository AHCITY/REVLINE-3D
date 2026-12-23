#include "ContentSync.h"
#include <mbedtls/sha256.h>
#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace median {
namespace {
// Explicit field lengths, little-endian words and IEEE floating-point bits.
// Never hash a C++ object's padding, an address or a platform-dependent path.
class Hash {
    mbedtls_sha256_context context{};
    static void check(int rc) { if(rc) throw std::runtime_error("Cannot compute content identity"); }
public:
    explicit Hash(std::string_view domain) {
        mbedtls_sha256_init(&context);
        check(mbedtls_sha256_starts(&context,0));
        text(domain);
    }
    ~Hash() { mbedtls_sha256_free(&context); }
    Hash(const Hash&)=delete;
    void bytes(const unsigned char* data,size_t length) {
        if(length) check(mbedtls_sha256_update(&context,data,length));
    }
    void word(std::uint32_t v) {
        std::uint8_t b[4];
        for(auto& x:b) {x=static_cast<std::uint8_t>(v);v>>=8;}
        bytes(b,sizeof b);
    }
    void text(std::string_view v) {
        word(static_cast<std::uint32_t>(v.size()));
        bytes(reinterpret_cast<const unsigned char*>(v.data()),v.size());
    }
    void number(float v) {
        static_assert(std::numeric_limits<float>::is_iec559&&sizeof(float)==4);
        std::uint32_t bits;
        std::memcpy(&bits,&v,sizeof bits);
        word(bits);
    }
    void tune(const Tuning& t) {
        for(auto x:{t.drive,t.brake,t.grip,t.steering,t.drag,t.wetLoss}) number(x);
    }
    void car(const CarModel& m,const Tuning& base) {
        text(m.name);
        for(auto x:{m.halfWidth,m.halfLength,m.tire,m.front,m.rear,m.beamHeight,m.tailHeight,m.track}) number(x);
        // Unmodified models retain their previous identity. The package digest
        // includes the declarations, this also checks their effective target.
        if(m.sideInset||m.frontInset||m.rearInset) {
            text("contact/1");
            number(m.sideInset); number(m.frontInset); number(m.rearInset);
        }
        tune(m.tuning.resolve(base));
    }
    Digest finish() {
        Digest out;
        check(mbedtls_sha256_finish(&context,out.data()));
        return out;
    }
};
}

std::string digestHex(const Digest& digest) {
    std::string out;
    const char* digits="0123456789abcdef";
    for(auto c:digest) {out+=digits[c>>4];out+=digits[c&15];}
    return out;
}

Digest meshDigest(std::string_view bytes) {
    Hash h("revline/obj/1");
    while(!bytes.empty()) {
        auto end=bytes.find('\n');
        auto line=bytes.substr(0,end);
        if(!line.empty()&&line.back()=='\r') line.remove_suffix(1);
        h.text(line);
        if(end==bytes.npos) break;
        bytes.remove_prefix(end+1);
    }
    return h.finish();
}

ModIdentity sharedIdentity(const Manifest& manifest,const std::map<std::string,Digest>& meshes) {
    Hash h("revline/package/2");
    h.text(manifest.id);
    h.text(manifest.version);
    h.word(manifest.api);
    // Position within repeated stages/props matters. Scalar declaration order doesn't.
    auto fields=manifest.entries;
    std::stable_sort(fields.begin(),fields.end(),[](auto& a,auto& b){return a.first<b.first;});
    for(auto& [key,value]:fields) if(synchronizedKey(key)) {h.text(key);h.text(value);}
    h.text("");
    for(auto& [name,hash]:meshes) {h.text(name);h.bytes(hash.data(),hash.size());}
    return {manifest.id,manifest.version,h.finish()};
}

void finalizeContent(Content& c) {
    auto byId=[](const auto& a,const auto& b){return a.id<b.id;};
    std::sort(c.sharedMods.begin(),c.sharedMods.end(),byId);
    std::sort(c.garage.begin(),c.garage.end(),byId);
    if(!c.garage.empty()) c.garage.insert(c.garage.begin(),{"-",c.player});
    c.gameplay=!c.sharedMods.empty();
    c.fingerprint={};
    if(!c.gameplay) return; // Exact stock identity for a purely local presentation.
    Hash h("revline/drive/2");
    h.word(c.sharedMods.size());
    for(auto& m:c.sharedMods) h.bytes(m.digest.data(),m.digest.size());
    h.tune(c.tune);
    for(float v:{c.density,c.cruise,c.rain,c.night,float(c.spacing),float(c.stageLength)}) h.number(v);
    h.word(c.knots.size());
    for(float k:c.knots) h.number(k);
    h.word(c.stages.size());
    for(auto& stage:c.stages) {
        h.text(stage.name); h.text(stage.sign); h.word(stage.biome);
        h.number(stage.night);h.number(stage.rain);
    }
    h.car(c.player,c.tune);
    for(auto& model:c.traffic) h.car(model,c.tune);
    h.word(c.garage.size());
    for(auto& entry:c.garage) {h.text(entry.id);h.car(entry.car,c.tune);}
    // Include the selected owner's identity even when two models have equal bounds.
    for(auto& [key,id]:c.sharedOwners) {h.text(key);h.text(id);}
    c.fingerprint=h.finish();
}
} // namespace median
