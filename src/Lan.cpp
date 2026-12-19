#include "Link.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#endif
#include <algorithm>
#include <vector>

namespace median {
namespace {
constexpr uint16_t port=42352;
constexpr int maxPayload=1400;

uint64_t endpoint(uint32_t ip,uint16_t number=port) {
    return (uint64_t(ip)<<16)|number;
}

// Limited broadcast alone often lands on just the default adapter. Add a
// directed broadcast per distinct local IPv4 subnet, plus same-PC discovery.
std::vector<uint64_t> discoveryTargets() {
    std::vector<uint64_t> targets{endpoint(INADDR_LOOPBACK)};
#ifdef _WIN32
    ULONG size=0;
    if(GetIpAddrTable(nullptr,&size,FALSE)==ERROR_INSUFFICIENT_BUFFER && size<=1024*1024) {
        std::vector<unsigned char> buffer(size);
        auto* table=reinterpret_cast<MIB_IPADDRTABLE*>(buffer.data());
        if(GetIpAddrTable(table,&size,FALSE)==NO_ERROR) {
            for(DWORD i=0;i<table->dwNumEntries && targets.size()<33;++i) {
                const auto& row=table->table[i];
                const auto ip=ntohl(row.dwAddr), mask=ntohl(row.dwMask);
                if(!ip || (ip>>24)==127 || !mask || mask>=0xfffffffeu) continue;
                const auto target=endpoint(ip|~mask);
                if(std::find(targets.begin(),targets.end(),target)==targets.end())
                    targets.push_back(target);
            }
        }
    }
#else
    ifaddrs* interfaces=nullptr;
    if(!getifaddrs(&interfaces)) {
        constexpr unsigned flags=IFF_UP|IFF_BROADCAST;
        for(auto* i=interfaces;i && targets.size()<33;i=i->ifa_next) {
            if((i->ifa_flags&flags)!=flags || !i->ifa_broadaddr || i->ifa_broadaddr->sa_family!=AF_INET) continue;
            const auto ip=ntohl(reinterpret_cast<sockaddr_in*>(i->ifa_broadaddr)->sin_addr.s_addr);
            const auto target=endpoint(ip);
            if(ip && std::find(targets.begin(),targets.end(),target)==targets.end()) targets.push_back(target);
        }
        freeifaddrs(interfaces);
    }
#endif
    if(targets.size()==1) targets.push_back(endpoint(INADDR_BROADCAST));
    return targets;
}

class Lan final : public Link {
#ifdef _WIN32
    SOCKET socket_=INVALID_SOCKET;
    bool started_=false;
#else
    int socket_=-1;
#endif
    std::string error_;
    std::vector<uint64_t> targets_;
public:
    explicit Lan(bool host) {
        error_="!LAN networking is unavailable.";
#ifdef _WIN32
        WSADATA info{};
        if(WSAStartup(MAKEWORD(2,2),&info)) return;
        started_=true;
        socket_=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(socket_==INVALID_SOCKET) return;
        u_long nonblocking=1;
        if(ioctlsocket(socket_,FIONBIO,&nonblocking)) return;
        const BOOL on=TRUE;
        if(setsockopt(socket_,SOL_SOCKET,host?SO_EXCLUSIVEADDRUSE:SO_BROADCAST,
                      reinterpret_cast<const char*>(&on),sizeof(on))) return;
#else
        socket_=::socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,IPPROTO_UDP);
        if(socket_<0) return;
        const int on=1;
        if(!host && setsockopt(socket_,SOL_SOCKET,SO_BROADCAST,&on,sizeof(on))) return;
#endif
        const int buffer=128*1024;
        setsockopt(socket_,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&buffer),sizeof(buffer));
        sockaddr_in local{};
        local.sin_family=AF_INET;
        local.sin_port=htons(host?port:0);
        if(::bind(socket_,reinterpret_cast<sockaddr*>(&local),sizeof(local))) {
            if(host) error_="!LAN host port is busy. Close the other lobby.";
            return;
        }
        if(!host) targets_=discoveryTargets();
        error_.clear();
    }

    ~Lan() override {
#ifdef _WIN32
        if(socket_!=INVALID_SOCKET) closesocket(socket_);
        if(started_) WSACleanup();
#else
        if(socket_>=0) ::close(socket_);
#endif
    }

    std::string status() const override { return error_; }

    bool send(uint64_t address,const std::string& binary) override {
        if(!error_.empty() || binary.empty() || binary.size()>maxPayload) return false;
        if(!address) {
            bool sent=false;
            for(auto target:targets_) sent|=send(target,binary);
            return sent;
        }
        if((address>>48) || !(address>>16) || !(address&0xffff)) return false;
        sockaddr_in to{};
        to.sin_family=AF_INET;
        to.sin_addr.s_addr=htonl(static_cast<uint32_t>(address>>16));
        to.sin_port=htons(static_cast<uint16_t>(address));
        const int size=static_cast<int>(binary.size());
        return sendto(socket_,binary.data(),size,0,reinterpret_cast<sockaddr*>(&to),sizeof(to))==size;
    }

    bool receive(uint64_t& address,std::string& binary) override {
        if(!error_.empty()) return false;
        char buffer[maxPayload+1]; // Detect oversized datagrams even on platforms silently truncating UDP.
        for(int attempt=0;attempt<4;++attempt) {
            sockaddr_in from{};
            socklen_t size=sizeof(from);
            const int n=recvfrom(socket_,buffer,sizeof(buffer),0,reinterpret_cast<sockaddr*>(&from),&size);
            if(n<0) {
#ifdef _WIN32
                const auto err=WSAGetLastError();
                if(err==WSAEMSGSIZE || err==WSAECONNRESET) continue;
#else
                if(errno==EINTR || errno==ECONNREFUSED) continue;
#endif
                return false;
            }
            if(!n || n>maxPayload || !from.sin_port || !from.sin_addr.s_addr) continue;
            if(!targets_.empty() && ntohs(from.sin_port)!=port) continue;
            address=endpoint(ntohl(from.sin_addr.s_addr),ntohs(from.sin_port));
            binary.assign(buffer,n);
            return true;
        }
        return false;
    }
};
}

std::unique_ptr<Link> lan(bool host) { return std::make_unique<Lan>(host); }

uint64_t lanAddress(const std::string& ipv4) {
    in_addr a{};
    if(ipv4.size()>15 || ipv4.find('\0')!=std::string::npos ||
       inet_pton(AF_INET,ipv4.c_str(),&a)!=1) return 0;
    const auto ip=ntohl(a.s_addr);
    return (ip>>24)>0 && (ip>>24)<224 ? endpoint(ip) : 0;
}
}
