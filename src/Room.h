#pragma once
#include "Link.h"
#include "Snapshot.h"
#include "Simulation.h"
#include <array>
#include <vector>

namespace median {
struct Identity {std::string name="Driver"; int car{},paint{};};
struct Pilot {
    Identity id;
    DriveInput input;
    uint32_t gearSequence{},shiftEvent{};
    int shiftDirection{};
    uint64_t endpoint{},key{};
    uint32_t last{},seq{},echo{},ping{},lastSnapshot{};
    Indicator lamp;
    int manual{},lights{-1};
    bool horn{},flash{},automatic{true},ready{},gone{},finalAck{},retired{};
};
struct Listing {
    uint64_t endpoint{},room{};
    uint32_t last{};
    std::string name;
    int count{};
};
struct ModIssue {std::string id,problem,action;};
class Room {
public:
    enum Stage {Idle,Search,Joining,Lobby,Drive,Results};
    Stage stage{Idle};
    int traffic=1;
    int difficulty=0;
    bool host{},online{},privateRoom{},competitive{},collisions{},classic{},weather{true};
    Mode mode{Mode::Rush};
    int me{},count{},models{};
    uint32_t tick{},seed{},round{};
    float countdown{};
    std::array<Pilot,4> players{};
    std::vector<Listing> found;
    std::vector<ModIssue> modIssues;
    std::string code,error,notice;
    uint32_t now{},lastHost{};
    unsigned stateHz{},stateCount{},sampleStart{};
    unsigned snapshotAge()const{return now-lastValid;}
    void open(bool web,bool server,std::string channel,const Identity& self,int choices,uint64_t address=0,uint16_t fixturePort=0);
    void discover();
    void close();
    void rulesChanged();
    void start();
    void rematch();
    void finish();
    bool requestCaution();
    bool caution()const{return stage==Drive&&cautionActive&&now-cautionAt<5000u;}
    void poll(Team& world);
    void publish(Team& world);
    void predict(Team& world,double dt);
    void signals();
    std::string status() const;
    static std::string generate();
    bool inGame() const {return stage==Drive||stage==Results;}
    bool connected() const {return stage>=Lobby;}
private:
    bool cautionActive=false,pendingCaution=false;
    uint32_t cautionAt=0;
    std::unique_ptr<Link> link;
    Snapshot codec;
    uint64_t serverAddr{},room{},key{};
    uint32_t lastSend{},lastState{},serial{},lastSerial{},echo{},noteTime{},sequence{},startAt{};
    uint32_t lastValid{},resultTime{},pendingSerial{},pendingStamp{};
    std::array<Pilot,4> pendingLights{};
    std::string pending;
    Identity identity;
    // Freeze the mounted set before opening a transport. No file I/O during negotiation.
    Digest fingerprint{};
    std::vector<ModIdentity> sharedMods;
    std::vector<ModIdentity> requiredMods;
    std::string firstMismatch;
    uint32_t reportSince{},reportSent{};
    int reportTotal{-1};
    uint32_t inviteWindow{};
    unsigned invites{};
    void parse(uint64_t from,const std::string& packet,Team& world);
    void send(uint64_t to,const std::string& data);
    void drop(int i,Team& world);
};
}
