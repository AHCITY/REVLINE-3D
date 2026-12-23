#include "Link.h"
#include "Profile.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>
#include <iostream>
#include <set>
using namespace median;
using namespace std::chrono_literals;
static uint64_t expect(Link& link,const std::string& desired) {
    for(int i=0;i<200;i++) {
        uint64_t addr=0;
        std::string msg;
        while(link.receive(addr,msg)) if(msg==desired) return addr;
        std::this_thread::sleep_for(5ms);
    }
    return 0;
}
int main() {
    const auto loop=lanAddress("127.0.0.1");
    assert(loop && !lanAddress("127.0.0.") && !lanAddress("255.255.255.255") &&
           !lanAddress("239.2.3.4") && !lanAddress("0.0.0.0") && !lanAddress(std::string("127.0.0.1\0",10)));
    auto host=lan(true);
    assert(host->status().empty());
    assert(lan(true)->status()[0]=='!');
    auto client=lan(false);
    assert(client->status().empty());
    assert(client->send(0,"discovery"));
    std::set<uint64_t> addresses;
    for(int i=0;i<50;++i) {
        std::string packet;
        uint64_t from{};
        while(host->receive(from,packet)) if(packet=="discovery") addresses.insert(from);
        std::this_thread::sleep_for(5ms);
    }
    assert(!addresses.empty());
    for(auto from:addresses) assert(host->send(from,"lobby"));
    assert(expect(*client,"lobby"));
    std::cout<<"Discovered host over "<<addresses.size()<<" interface(s)\n";
    std::set<uint64_t> unique;
    auto a=lan(false),b=lan(false);
    std::string binary(1400,'\0');binary[937]='x';
    for(auto peer:{a.get(),b.get(),client.get()}) {
        assert(!peer->send(loop,std::string(1401,'a')));
        assert(!peer->send(loop,""));
        assert(peer->send(loop,binary));
        auto source=expect(*host,binary);
        assert(source && unique.insert(source).second);
        assert(host->send(source,binary));
        assert(expect(*peer,binary)==loop);
    }
    host.reset();
    host=lan(true);
    assert(host->status().empty());
    std::cout<<"LAN test passed\n";
    Indicator i;
    i.tick(1,false);assert(!i.side);
    i.tick(-1);assert(i.side==-1);
    i.tick(-1,false);assert(!i.side);
    i.select(1);
    for(int k=0;k<1000;++k) i.tick(-1,k%2);
    assert(i.side==1);
    i.select(2);
    for(int k=0;k<1000;++k) i.tick(-1,k%2);
    assert(i.side==2);
    i.select(2);
    i.tick(-1);assert(!i.side);
    i.tick(0);i.tick(-1);assert(i.side==-1);
    std::filesystem::create_directories(".qa");
    Profile save(".qa/lan-blinkers.txt");
    assert(save.settings.autoBlinkers);
    save.settings.autoBlinkers=false;assert(save.save());
    Profile loaded(".qa/lan-blinkers.txt");
    assert(loaded.load() && !loaded.settings.autoBlinkers);
    std::ifstream file(".qa/lan-blinkers.txt");
    std::ofstream old(".qa/lan-legacy.txt");
    std::string line;
    while(std::getline(file,line)) {
        if(line.find("OPTIONS ")==0) line="OPTIONS 0 0 -"; // Literal legacy record, independent of new optional fields.
        old<<line<<"\n";
    }
    old.close();
    Profile legacy(".qa/lan-legacy.txt");
    assert(legacy.load() && legacy.settings.autoBlinkers);
    std::cout<<"Indicator and profile test passed\n";
}
