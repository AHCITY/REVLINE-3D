#include "../src/Link.h"
#include <windows.h>
#include <iostream>
#include <array>
using namespace median;
int main() {
    std::string code="QA"+std::to_string(GetTickCount64())+std::to_string(GetCurrentProcessId());
    auto host=internet(true,code);
    auto timeout=GetTickCount64()+35000;
    auto ready=[&](Link& l) {
        std::string s=l.status();
        if(!s.empty()&&s[0]=='!') {std::cout<<s<<std::endl;exit(2);}
        if(GetTickCount64()>timeout){std::cout<<"Timeout "<<s<<std::endl;exit(3);}
        return s.empty();
    };
    while(!ready(*host)) Sleep(10);
    std::cout<<"Host ready."<<std::endl;
    std::array<std::unique_ptr<Link>,3> clients;
    for(auto& c:clients)c=internet(false,code);
    int counts[3]{},sent[3]{};
    unsigned mask=0;
    DWORD first=GetTickCount();
    for(;;){
        uint64_t id; std::string packet;
        while(host->receive(id,packet)){
            if(id<2||id>5||packet.size()!=1400) return 4;
            mask|=1<<id;
            if (!host->send(id,packet)) return 5;
        }
        for(int i=0;i<3;i++){
            if(!ready(*clients[i]))continue;
            std::string pattern;
            for (int j=0;j<1400;++j) pattern+=char(j+i);
            if(!clients[i]->send(1,pattern)||clients[i]->send(1,pattern+"!"))return 6;
            ++sent[i];
            while(clients[i]->receive(id,packet)){
                if(id!=1||packet!=pattern) return 7;
                ++counts[i];
            }
        }
        if(counts[0]>=30&&counts[1]>=30&&counts[2]>=30 && mask<32){
            clients[0].reset(); clients[0]=internet(false,code); counts[0]=0;sent[0]=0;
            std::cout<<"Rejoining"<<std::endl;
        }
        if(counts[0]>=110&&counts[1]>=110&&counts[2]>=110)break;
        Sleep(33);
    }
    for(int i=0;i<3;i++)std::cout<<counts[i]<<"/"<<sent[i]<<" echoes"<<std::endl;
    std::cout<<"Elapsed "<<GetTickCount()-first<<" ms, mask "<<mask<<std::endl;
    for(uint64_t id=2;id<=5;id++)for(int n=0;n<3;n++)host->send(id,"closed");
    host.reset();
    for(auto& c:clients){
        auto deadline=GetTickCount64()+3000;
        uint64_t id; std::string packet;
        while(GetTickCount64()<deadline){
            if(c->receive(id,packet)&&packet=="closed")break;
            Sleep(5);
        }
        if(packet!="closed")return 9;
    }
    std::cout<<"Close packets drained"<<std::endl;
    return mask==60?0:8;
}
