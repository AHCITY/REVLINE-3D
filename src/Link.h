#pragma once
#include <string>
#include <cstdint>
#include <memory>

namespace median {
struct Link {
    virtual ~Link()=default;
    virtual bool send(uint64_t address,const std::string& binary)=0;
    virtual bool receive(uint64_t& address,std::string& binary)=0;
    virtual std::string status() const=0;
};
std::unique_ptr<Link> internet(bool host,const std::string& code,uint16_t fixturePort=0);
// Process exit only, after all links and any test signaling server are gone.
void shutdownInternet();
std::unique_ptr<Link> lan(bool host);
uint64_t lanAddress(const std::string& ipv4);
}
