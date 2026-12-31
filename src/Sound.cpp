#include "Sound.h"
#include "Paths.h"
#include "Content.h"

#include <SDL3/SDL.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <vector>
#include <algorithm>
#include <array>
#include <cmath>
#include <ostream>

namespace median {

void SoundState::observe(const Player& listener,const Car& car) {
    float dz=float(car.s-listener.s),dx=car.x-listener.x;
    if(!std::isfinite(dz)||!std::isfinite(dx)||std::abs(dz)>39||std::abs(dx)>18)return;
    RoadSource item{car.id?car.id:0xffffffffu,car.body,dz,dx,listener.speed-car.speed,car.speed};
    if(!std::isfinite(item.speed)||!std::isfinite(item.closing))return;
    for(auto& entry:nearby){
        if(!entry.id){entry=item;return;}
        if(item.gap*item.gap+item.side*item.side < entry.gap*entry.gap+entry.side*entry.side)
            std::swap(entry,item);
    }
}
namespace {

std::vector<short> soundtrack;
constexpr int kSampleRate = 48000;
constexpr float kSecond = 1.0f / kSampleRate;
constexpr int kBlockFrames = 576;
constexpr int kTableSize = 2048;
constexpr int kBeatFrames = 30000;
constexpr int kBarFrames = kBeatFrames * 4;

using Block = std::array<std::int16_t, kBlockFrames * 2>;

float range(float value, float lo, float hi) {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : lo;
}

float unit(float value) { return range(value, 0.0f, 1.0f); }

float follow(float& history, float value, float alpha) {
    history += (value - history) * alpha;
    return history;
}

void decay(float& envelope, float decayPerFrame) {
    envelope = envelope > .00001f ? envelope * decayPerFrame : 0.0f;
}

float nextPhase(float& phase, float frequency) {
    phase += frequency * kSecond;
    if (phase >= 1) phase -= 1;
    return phase;
}

float midiFrequency(int note) {
    return 440.0f * std::exp2((note - 69) / 12.0f);
}

class Oscillators {
public:
    Oscillators() {
        for (int i = 0; i < kTableSize; ++i)
            sine_[i] = static_cast<float>(std::sin(i * 2 * kPi / kTableSize));
    }

    float sine(float cycle) const {
        if (cycle < 0) cycle += 1;
        const float scaled = cycle * kTableSize;
        const int whole = static_cast<int>(scaled);
        const int index = whole & (kTableSize - 1);
        const int next = (index + 1) & (kTableSize - 1);
        return sine_[index] + (sine_[next] - sine_[index]) * (scaled - whole);
    }

private:
    std::array<float, kTableSize> sine_{};
};

struct Stereo {
    float left{}, right{};

    void centre(float level) {
        left += level;
        right += level;
    }

    void pan(float level, float position) {
        left += level * (1.0f - .55f * position);
        right += level * (1.0f + .55f * position);
    }
};

#include "DriveAudio.inl"

using MixBuffer=std::array<Stereo,kBlockFrames>;
class Mixer {
public:
    void controls(const SoundState& state);
    void render(Block& block,MixBuffer* sum=nullptr,float gain=1,float pan=0);
    void listener(unsigned seat){ random_^=0x9e3779b9u*seat; }
    void musicTarget(float level){wantedMusic_=level;}

private:
    DriveAudio audio_;
    void dynamic(Stereo& mix,float white);
    float noise();
    float engineTone(float rpm, float load, float cabin, float whiten);
    void roadTone(Stereo& mix, float speed, float slip, float cabin, float whiten,
                  float density);
    float trafficTone(float whiten);
    float events(float whiten, float trafficRumble);
    void music(Stereo& mix, float level);

    Oscillators waves_;
    SoundState targets_;
    std::uint32_t random_{0xd97ab123u};
    bool driving_{};
    float peerPhase_[4]{}, peerLevel_[4]{};
    float hornLevel_{}, hornLow_{}, hornHigh_{};
    float lastImpact_{};
    unsigned lastScore_{}, lastClick_{};
    int lastGear_{};
    float wantedCabin_{}, wantedRun_{}, wantedMusic_{1}, wantedMaster_{1}, wantedTraffic_{};

    float rpm_{1200}, load_{}, speed_{}, slip_{}, cabin_{}, amount_{}, menu_{}, master_{}, engine_{1};
    float shoulder_{};
    float trafficGain_{}, trafficPan_{}, trafficPitch_{105};
    float enginePhase_{}, engineBody_{}, engineGrain_{}, turboPhase_{}, turboLoad_{};
    float windFast_{}, windMid_{}, windSlow_{}, windRight_{}, skidRough_{};
    float skidPhase_{}, trafficPhase_{}, trafficNoise_{};

    float shiftCut_{}, shiftThud_{}, shiftPhase_{};
    float crashThud_{}, crashGrind_{}, crashPhase_{};
    float cueAge_{1}, cueTop_{}, cueRoot_{}, cueRootPhase_{}, cueTopPhase_{};
    float click_{}, clickPhase_{};
    double cursor_[4]{0,0,0,1e9};
    float sample(int i,float rate=1){
        const auto& clip=i==0&&size_t(targets_.engineClip)<content.engines.size()?content.engines[targets_.engineClip]:content.samples[i];
        auto& pos=cursor_[i];
        if(clip.empty()||pos>=clip.size())return 0;
        size_t j=size_t(pos);
        float out=clip[j]+(clip[(j+1)%clip.size()]-clip[j])*float(pos-j);
        pos+=rate;
        if(i!=3&&pos>=clip.size())pos-=clip.size();
        return out;
    }

    unsigned songFrame_{};
    std::array<float, 4> padPhase_{}, padFrequency_{};
    float arpPhase_{}, arpFrequency_{}, arpEnvelope_{};
};

void Mixer::controls(const SoundState& state) {
    if(targets_.engineClip!=state.engineClip)cursor_[0]=0;
    targets_ = state;
    targets_.rpm = range(state.rpm, 700, 9400);
    targets_.load = unit(state.load);
    targets_.speed = range(state.speed, 0, 120);
    targets_.slip = unit(std::abs(state.slip));
    targets_.engine = unit(state.engine);
    targets_.trafficPan = range(state.trafficPan, -1, 1);
    targets_.trafficClosing = range(state.trafficClosing, 0, 90);
    targets_.trafficDistance = std::isfinite(state.trafficDistance) ? state.trafficDistance : 100.0f;
    if(!audio_.bank)targets_.classic=true;
    if(!targets_.classic)audio_.update(targets_,driving_,lastGear_);
    wantedRun_ = state.driving && !state.paused ? 1.0f : 0.0f;
    wantedMusic_ = wantedRun_ > 0 ? (soundtrack.empty()?0.f:.72f) : (state.paused ? .64f : 1.0f);
    wantedMaster_ = state.mute ? 0.0f : unit(state.master);
    wantedCabin_ = state.camera == Camera::Cockpit ? 1.0f : 0.0f;
    if (state.camera == Camera::Hood) wantedCabin_ = .19f;
    const float proximity = unit(1.0f - std::abs(targets_.trafficDistance) / 27.0f);
    wantedTraffic_ = proximity * proximity * (.37f + .63f * unit(targets_.trafficClosing / 25));

    if (driving_ && wantedRun_ > 0 && lastGear_ && state.gear != lastGear_) {
        shiftCut_ = state.gear > lastGear_ ? .85f : .45f;
        shiftThud_ = .28f + .72f * targets_.load;
        shiftPhase_ = 0;
    }

    const float impact = unit(std::abs(state.impact));
    if ((driving_ || wantedRun_ > 0) && impact > .11f && impact > lastImpact_ + .07f) {
        crashThud_ = std::max(crashThud_, .34f + .66f * impact);
        crashGrind_ = std::max(crashGrind_, impact);
        crashPhase_ = 0;
    }
    if (state.scoreEvent && state.scoreEvent != lastScore_ && (driving_ || wantedRun_ > 0)) {
        cueAge_ = 0;
        cueRoot_ = state.grade == PassGrade::Clean ? 523.25f : 587.33f;
        cueTop_ = state.grade == PassGrade::Razor ? 1174.66f : 880.0f;
        cueRootPhase_ = cueTopPhase_ = 0;
    }
    if (state.uiEvent && state.uiEvent != lastClick_) {
        click_ = content.samples[3].empty()?1:0;
        cursor_[3]=0;
        clickPhase_ = 0;
    }
    driving_ = wantedRun_ > 0;
    lastImpact_ = impact;
    lastGear_ = state.gear;
    lastScore_ = state.scoreEvent;
    lastClick_ = state.uiEvent;
}

float Mixer::noise() {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return (random_ & 0xffffu) * (1.0f / 32767.5f) - 1.0f;
}

float Mixer::engineTone(float rpm, float load, float cabin, float whiten) {
    // Six cylinders fire evenly across two crank revolutions.
    const float crank = nextPhase(enginePhase_, rpm / 60.0f);
    const float firing = crank * 3;
    const float highRevs = unit((rpm - 1700.0f) / 5200.0f);
    const float body = .62f * waves_.sine(firing) + .25f * waves_.sine(firing * 2 + .15f)
                     + .13f * waves_.sine(crank + .30f);
    const float bark = .31f * waves_.sine(firing * 3 + .31f)
                     + .20f * waves_.sine(firing * 4 + .22f)
                     + .12f * waves_.sine(firing * 5 + .09f)
                     + .09f * waves_.sine(firing * 7 + .17f);
    const float texture = follow(engineGrain_, whiten, .20f) * (1 + body * .65f);
    const float drive = (.24f + .46f * load) * (1 - shiftCut_ * .78f);
    const float note = drive * (body + bark * (.25f + .65f * load + .19f * highRevs)
                              + texture * (.07f + .2f * load));
    const float exhaust = follow(engineBody_, note, .26f - .19f * cabin);
    const float boost = follow(turboLoad_, load * highRevs, .0004f);
    const float spool = nextPhase(turboPhase_, 690 + boost * 1050 + rpm * .11f);
    const float compressor = waves_.sine(spool + .014f * waves_.sine(crank)) * boost * .016f;
    return exhaust * (1.0f + .13f * cabin) + compressor;
}

void Mixer::roadTone(Stereo& mix, float speed, float slip, float cabin, float whiten,
                     float density) {
    const float gust = follow(windFast_, whiten, .225f - .095f * cabin);
    const float roll = follow(windMid_, whiten, .06f);
    const float buffeting = follow(windSlow_, roll, .013f);
    const float otherGust = follow(windRight_, noise(), .19f - .095f * cabin);
    const float speedRatio = unit(speed / 80.0f);
    const float windLevel = density * speedRatio * (.22f + .42f * speedRatio)
                          * (1 - .56f * cabin);
    const float roadLevel = density * speedRatio * (.19f + .07f * cabin);
    mix.left += windLevel * (.75f * gust + .25f * otherGust) + roadLevel * (roll + buffeting);
    mix.right += windLevel * (.70f * gust + .30f * otherGust) + roadLevel * (roll + buffeting);
    mix.centre(shoulder_ * density * speedRatio * (.24f * whiten + .30f * gust + .25f * buffeting));
    const float skid = unit((slip - .09f) / .64f) * unit(speed / 18.0f);
    const float rough = follow(skidRough_, whiten, .105f);
    const float phase = nextPhase(skidPhase_, 390 + 430 * skid + 80 * rough);
    const float squeal = rough * .63f + waves_.sine(phase) * .25f
                       + waves_.sine(phase * 2 + .21f) * .12f;
    mix.centre(squeal * skid * .115f * density * (1 - .37f * cabin));
}

float Mixer::trafficTone(float whiten) {
    const float distance = targets_.trafficDistance;
    const float approach = unit(targets_.trafficClosing / 50.0f);
    const float doppler = std::clamp(distance / 3.0f, -1.0f, 1.0f) * approach;
    const float pitch = follow(trafficPitch_, 104 + 27 * doppler + 18 * approach, .003f);
    const float phase = nextPhase(trafficPhase_, pitch);
    return .13f * waves_.sine(phase) + .075f * waves_.sine(phase * 2 + .15f)
         + .29f * follow(trafficNoise_, whiten, .19f);
}

float Mixer::events(float whiten, float trafficRumble) {
    decay(shiftCut_, .99953f);
    decay(shiftThud_, .9994f);
    decay(crashThud_, .99984f);
    decay(crashGrind_, .99990f);
    decay(click_, .9983f);

    const float shift = nextPhase(shiftPhase_, 72 + 78 * shiftThud_);
    const float crash = nextPhase(crashPhase_, 27 + 82 * crashThud_);
    const float click = nextPhase(clickPhase_, 575 + 405 * click_);
    float cue = 0;
    if (cueAge_ < .31f) {
        const float root = nextPhase(cueRootPhase_, cueRoot_);
        const float top = nextPhase(cueTopPhase_, cueTop_);
        const float tail = unit(1 - cueAge_ * 3.25f);
        const float envelope = std::min(cueAge_ * 212, 1.0f) * tail;
        const float topEnvelope = unit((cueAge_ - .052f) * 160.0f);
        const float first = waves_.sine(root) + .24f * waves_.sine(root * 2);
        const float second = waves_.sine(top) + .22f * waves_.sine(top * 3);
        cue = (first * .075f + second * topEnvelope * .07f) * envelope * tail;
        cueAge_ += kSecond;
    }

    const float knock = (waves_.sine(shift) * .033f + whiten * .09f) * shiftThud_ * engine_;
    const float crush = (waves_.sine(crash) * .37f + whiten * .31f) * crashThud_
                      + (trafficRumble * .36f + whiten * .065f) * crashGrind_;
    if(!targets_.classic) {
        // Low structure hit followed by a shorter sheet-metal ring and scrape.
        auto& d=audio_;
        float ring=waves_.sine(nextPhase(d.metal,427+crashThud_*180))
                  +.52f*waves_.sine(nextPhase(d.shard,1261+crashThud_*247));
        float scrape=follow(d.grit,whiten,.34f)-follow(d.body,whiten,.057f);
        float hit=crashThud_*(.39f*waves_.sine(crash)+.36f*scrape+.095f*ring*crashThud_)
            +crashGrind_*(.21f*scrape+.29f*d.body);
        return knock+targets_.effects*(cue*.77f+hit+waves_.sine(click)*click_*.061f);
    }
    return knock+targets_.effects*(cue+crush+waves_.sine(click)*click_*.073f);
}

void Mixer::music(Stereo& mix, float level) {
    level*=targets_.music;
    if(!soundtrack.empty()){
        mix.left+=soundtrack[songFrame_++]*level/65536.f;
        mix.right+=soundtrack[songFrame_++]*level/65536.f;
        if(size_t(songFrame_)>=soundtrack.size())songFrame_=0;
        return;
    }
    constexpr int chords[4][4] = {{40, 59, 62, 67}, {36, 55, 59, 64},
                                 {43, 57, 59, 62}, {38, 57, 64, 66}};
    constexpr int sequence[8] = {1, 2, 3, 2, 1, 3, 2, 3};
    const int barFrame = songFrame_ % kBarFrames;
    const int chord = songFrame_ / kBarFrames;
    if (barFrame == 0) {
        for (int i = 0; i < 4; ++i) padFrequency_[i] = midiFrequency(chords[chord][i]);
    }
    if (barFrame % (kBeatFrames / 2) == 0) {
        const int step = barFrame / (kBeatFrames / 2);
        arpFrequency_ = midiFrequency(chords[chord][sequence[step]] + (step % 3 == 1 ? 12 : 0));
        arpEnvelope_ = step % 2 == 0 ? 1.0f : .56f;
        arpPhase_ = 0;
    }
    const float fade = unit(barFrame / 9600.0f) * unit((kBarFrames - barFrame) / 14500.0f);
    for (int i = 0; i < 4; ++i) {
        const float phase = nextPhase(padPhase_[i], padFrequency_[i]);
        const float tone = waves_.sine(phase + .035f * waves_.sine(phase * 2 + .19f))
                         + .12f * waves_.sine(phase * 2 + .15f);
        mix.pan(tone * fade * level * (i == 0 ? .053f : .031f), (i - 1.5f) * .39f);
    }
    const float arp = nextPhase(arpPhase_, arpFrequency_);
    const float attack = unit((barFrame % (kBeatFrames / 2)) / 450.0f);
    const float pluck = waves_.sine(arp + .08f * waves_.sine(arp * 2)) + .25f * waves_.sine(arp * 3);
    mix.pan(pluck * attack * arpEnvelope_ * level * .085f, chord % 2 ? .46f : -.46f);
    arpEnvelope_ *= .99972f;
    songFrame_ = (songFrame_ + 1) % (kBarFrames * 4);
}

std::int16_t pcm(float sample) {
    const float rounded = sample / (1 + std::abs(sample) * .48f);
    return static_cast<std::int16_t>(std::clamp(rounded, -1.0f, 1.0f) * 32767);
}

void Mixer::dynamic(Stereo& mix,float white) {
    auto& d=audio_;
    const auto& s=targets_;
    float speed=unit(speed_/81.f);
    float wet=follow(d.wet,unit(s.rain)*s.weatherVolume*(content.precipitation==0?1.f:0.f),.00025f);
    float side=follow(d.side,range(s.lateral,-1,1),.0008f);
    follow(d.shelter,unit(s.shelter),.00054f);
    follow(d.front,s.camera==Camera::Hood?.84f:s.camera==Camera::Bumper?1.f:0.f,.00083f);
    float motor=d.motor(waves_,s.voice,rpm_,load_,cabin_,shiftCut_,white)*engine_;
    float horn=s.effects*d.local.honk(waves_,s.localHorn&&wantedRun_>0,s.voice)*(1-.31f*cabin_);
    mix.centre(motor+horn);
    // Early reflections from cabin and elevated concrete decks.
    auto tap=[&](unsigned delay){return d.reflection[(d.cursor-delay)&4095];};
    float source=motor+.65f*horn;
    d.reflection[d.cursor]=source;
    mix.left+=cabin_*(.118f*tap(73)+.063f*tap(233))+d.shelter*(.22f*tap(1153)+.105f*tap(2255));
    mix.right+=cabin_*(.103f*tap(109)+.074f*tap(281))+d.shelter*(.20f*tap(1365)+.12f*tap(2485));
    d.cursor=(d.cursor+1)&4095;
    for(int i=0;i<4;++i){
        auto& p=d.peers[i];
        float target=s.peerRpm[i]>0?unit(s.peerGain[i]):0;
        if(target==0&&p.gain<.00001f)continue;
        follow(p.gain,target,.0011f);
        follow(p.pan,range(s.peerPan[i],-1,1),.0015f);
        follow(p.rpm,range(s.peerRpm[i]*s.peerPitch[i],850,9900),.0013f);
        follow(p.load,unit(s.peerLoad[i]),.001f);
        float tone=p.read(d.bank,s.peerVoice[i],p.rpm,p.load);
        float filtered=follow(p.filter,tone,.13f+.18f*p.gain);
        float signal=p.honk(waves_,s.peerHorn[i],s.peerVoice[i]);
        mix.pan(p.gain*(1-.38f*cabin_)*(filtered*engine_*(.29f+.34f*p.load)+signal*.89f*s.effects),p.pan);
    }
    Stereo vehicles;
    for(auto& passing:d.traffic)if(passing.wanted||passing.level>.00001f)
        passing.play(vehicles,waves_,noise(),cabin_,wet);
    mix.left+=vehicles.left*s.trafficVolume;mix.right+=vehicles.right*s.trafficVolume;
    mix.left+=s.effects*d.ears[0].road(noise(),speed,cabin_,wet,slip_,shoulder_);
    mix.right+=s.effects*d.ears[1].road(noise(),speed,cabin_,wet,slip_,shoulder_);
    float skid=unit((slip_-.052f)/.63f)*unit(speed_/16)*(1-.24f*wet);
    float grain=follow(d.rubber,noise(),.145f);
    float phase=nextPhase(d.skid,530+397*skid+108*grain+52*waves_.sine(nextPhase(d.drift,8.3f)));
    float scrub=.17f*grain+.077f*waves_.sine(phase+grain*.22f)+.029f*waves_.sine(phase*2);
    mix.pan(s.effects*.5f*skid*scrub*(1-.34f*cabin_),-side*.68f);
    mix.centre(s.effects*cabin_*d.tick*(.063f*waves_.sine(nextPhase(d.tickPhase,d.tickHz))+.074f*white));
    decay(d.tick,.9963f);
    mix.left*=amount_;mix.right*=amount_;
}

void Mixer::render(Block& block,MixBuffer* sum,float gain,float pan) {
    for (int frame = 0; frame < kBlockFrames; ++frame) {
        follow(rpm_, targets_.rpm, .00135f);
        follow(load_, targets_.load, .0011f);
        follow(speed_, targets_.speed, .0007f);
        follow(slip_, targets_.slip, .0027f);
        follow(cabin_, wantedCabin_, .0009f);
        follow(amount_, wantedRun_, .00137f);
        follow(menu_, wantedMusic_, .00027f);
        follow(master_, wantedMaster_, .0015f);
        follow(engine_, targets_.engine, .0014f);
        follow(shoulder_, targets_.offRoad ? 1.0f : 0.0f, .0015f);
        follow(trafficGain_, wantedTraffic_, .002f);
        follow(trafficPan_, targets_.trafficPan, .002f);

        Stereo mix;
        const float whiten = noise();
        if(!targets_.classic){
            if(amount_>.00001f)dynamic(mix,whiten);
            mix.centre(events(whiten,0));
        }else{
            mix.centre(engineTone(rpm_, load_, cabin_, whiten) * amount_ * engine_);
            // Keep one mix and one main engine, with quieter stereo voices for teammates.
            for(int i=0;i<4;++i) {
                if(targets_.peerRpm[i]==0 && peerLevel_[i]<.0001f) continue;
                follow(peerLevel_[i],targets_.peerRpm[i]>0?.021f+.030f*targets_.peerLoad[i]:0.f,.001f);
                float ph=nextPhase(peerPhase_[i],std::max(1000.f,targets_.peerRpm[i])*(2.96f+.03f*i)/60);
                mix.pan((waves_.sine(ph)+.36f*waves_.sine(2*ph))*amount_*engine_*peerLevel_[i],(i%2)?.64f:-.64f);
            }
            // Paired electric horns. Continuous phases and a short release avoid clicks on taps.
            const bool honk=targets_.horn && wantedRun_>0;
            follow(hornLevel_,honk?1.f:0.f,honk?.0045f:.0013f);
            if(hornLevel_>.0001f) {
                const float a=nextPhase(hornLow_,399+7*hornLevel_);
                const float b=nextPhase(hornHigh_,499+9*hornLevel_);
                const float brass=waves_.sine(a)+.92f*waves_.sine(b)
                    +.46f*(waves_.sine(2*a)+waves_.sine(2*b))+.24f*waves_.sine(3*a);
                mix.centre(targets_.effects*.19f*hornLevel_*brass*(1-.22f*cabin_));
            }
            roadTone(mix, speed_, slip_, cabin_, whiten, amount_*targets_.effects);
            const float passing = trafficTone(whiten);
            mix.pan(targets_.trafficVolume * passing * trafficGain_ * amount_ * (1 - .47f * cabin_), trafficPan_);
            mix.centre(events(whiten, passing));
        }
        if (menu_ > .001f) music(mix, menu_);
        // Additive, predecoded sample layers in both mixer presets.
        if(amount_>.0001f){
            if(targets_.engineClip>=0||!content.samples[0].empty())mix.centre(sample(0,range(rpm_/3600.f,.35f,2.6f))*amount_*engine_*(.13f+.14f*load_));
            if(!content.samples[1].empty())mix.pan(sample(1,range(1+targets_.trafficClosing*.008f,.55f,1.5f))*targets_.trafficVolume*trafficGain_*amount_*.35f,trafficPan_);
            if(!content.samples[2].empty())mix.centre(sample(2)*targets_.effects*amount_*.13f*(1-.55f*cabin_));
        }
        if(!content.samples[3].empty())mix.centre(sample(3)*targets_.effects*.3f);

        if(!targets_.classic){
            // Stereo-linked soft knee preserves direction on simultaneous peaks.
            float peak=std::max(std::abs(mix.left),std::abs(mix.right));
            float excess=std::max(0.f,peak-.72f);
            float attenuation=1/(1+excess*.83f);
            mix.left*=attenuation; mix.right*=attenuation;
        }
        if(sum){
            (*sum)[frame].left+=mix.left*master_*gain*(1-.55f*pan);
            (*sum)[frame].right+=mix.right*master_*gain*(1+.55f*pan);
            continue;
        }
        block[frame * 2] = pcm(mix.left * master_);
        block[frame * 2 + 1] = pcm(mix.right * master_);
    }
}

// Independent resamplers, filter history, shifts, horn envelopes and cabin for
// every seat. Share only the immutable bank and the final stereo output.
struct SceneMixer {
    std::array<Mixer,4> listeners;
    MixBuffer sum{};
    std::array<float,4> pan{};
    int count=1;
    float gain=1;
    SceneMixer(){for(unsigned i=1;i<listeners.size();++i)listeners[i].listener(i);}
    void controls(const SoundScene& scene){
        count=std::clamp(scene.count,1,4);
        pan=scene.pan;
        bool live=false;
        for(int i=0;i<count;++i){
            listeners[i].controls(scene.seats[i]);
            live|=scene.seats[i].driving;
        }
        gain=1/std::sqrt(float(count));
        if(count>1){
            const float music=scene.seats[0].paused?.64f:live?(soundtrack.empty()?0.f:.72f):1.f;
            listeners[0].musicTarget(music/gain);
            for(int i=1;i<count;++i)listeners[i].musicTarget(0);
        }
    }
    void render(Block& block){
        if(count==1){listeners[0].render(block);return;}
        sum.fill({});
        for(int i=0;i<count;++i)
            listeners[i].render(block,&sum,gain,range(pan[i],-.6f,.6f));
        for(int i=0;i<kBlockFrames;++i){
            const auto& s=sum[i];
            float peak=std::max(std::abs(s.left),std::abs(s.right));
            float scale=1/(1+std::max(0.f,peak-.85f)*.86f);
            block[i*2]=pcm(s.left*scale);
            block[i*2+1]=pcm(s.right*scale);
        }
    }
};

double rms(const Block& block) {
    double sum = 0;
    for (std::int16_t sample : block) sum += double(sample) * double(sample);
    return std::sqrt(sum / block.size()) / 32767;
}

double stereoRms(const Block& block) {
    double sum = 0;
    for (int i = 0; i < kBlockFrames; ++i) {
        const double difference = block[i * 2] - block[i * 2 + 1];
        sum += difference * difference;
    }
    return std::sqrt(sum / kBlockFrames) / 32767;
}

double eventRms(const SoundState& first, const SoundState& triggered) {
    Mixer before, after;
    Block baseline{}, withEvent{};
    before.controls(first);
    after.controls(first);
    for (int i = 0; i < 20; ++i) {
        before.render(baseline);
        after.render(withEvent);
    }
    after.controls(triggered);
    before.render(baseline);
    after.render(withEvent);
    double difference = 0;
    for (std::size_t i = 0; i < baseline.size(); ++i) {
        const double delta = baseline[i] - withEvent[i];
        difference += delta * delta;
    }
    return std::sqrt(difference / baseline.size()) / 32767;
}

} // namespace

struct Sound::Output {
    SDL_AudioStream* stream{};
    SceneMixer mixer;
    Block block{};
    std::atomic<unsigned> submitted{},errors{};

    // The game thread and audio callback each own a slot. Publish the most
    // recent complete state through a third slot without blocking either thread.
    static constexpr unsigned dirty=4;
    std::array<SoundScene,3> states{};
    unsigned writer=0,reader=1;
    std::atomic<unsigned> pending{2};
    void publish(const SoundScene& state) {
        states[writer]=state;
        writer=pending.exchange(writer|dirty,std::memory_order_acq_rel)&~dirty;
    }

    static void SDLCALL play(void* context,SDL_AudioStream* stream,int additional,int) {
        if(additional<=0) return;
        auto& out=*static_cast<Output*>(context);
        if(out.pending.load(std::memory_order_acquire)&dirty)
            out.reader=out.pending.exchange(out.reader,std::memory_order_acq_rel)&~dirty;
        out.mixer.controls(out.states[out.reader]);
        // SDL asks for byte counts in the source format and converts to the
        // active device. Never enqueue more than one block past its request.
        while(additional>0) {
            out.mixer.render(out.block);
            if(!SDL_PutAudioStreamData(stream,out.block.data(),int(sizeof(Block)))) {
                out.errors.fetch_add(1,std::memory_order_relaxed);
                return;
            }
            out.submitted.fetch_add(1,std::memory_order_relaxed);
            additional-=int(sizeof(Block));
        }
    }
};

Sound::Sound() = default;
Sound::~Sound() { shutdown(); }

bool Sound::init() {
    if(output_) return true;
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES,"512",SDL_HINT_DEFAULT);
    if(!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    soundtrack.clear();
    try{
        auto file=dataRoot()/"Manager"/"menu.pcm";
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        auto size=std::streamoff(in.tellg());
        if(size>0&&size<=48000*4*360&&size%4==0&&!isLink(file)){
            soundtrack.resize(size/2);in.seekg(0);
            if(!in.read(reinterpret_cast<char*>(soundtrack.data()),size))soundtrack.clear();
        }
    }catch(...){soundtrack.clear();SDL_Log("Custom music unavailable");}
    output_=std::make_unique<Output>();
    output_->states[output_->reader].seats[0].mute=true;
    const SDL_AudioSpec spec{SDL_AUDIO_S16,2,kSampleRate};
    output_->stream=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                              &spec,Output::play,output_.get());
    if(!output_->stream||!SDL_ResumeAudioStreamDevice(output_->stream)) {
        shutdown();
        return false;
    }
    return true;
}

void Sound::update(const SoundState& state) {
    if(output_){SoundScene scene;scene.seats[0]=state;output_->publish(scene);}
}
void Sound::updateScene(const SoundScene& scene){
    if(output_)output_->publish(scene);
}

Sound::Stats Sound::stats() const {
    Stats result{};
    if(!output_) return result;
    result.blocks=output_->submitted.load(std::memory_order_relaxed);
    result.writeErrors=output_->errors.load(std::memory_order_relaxed);
    SDL_AudioSpec spec{};
    if(SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(output_->stream),&spec,&result.periodFrames))
        result.deviceHz=spec.freq;
    return result;
}

void Sound::shutdown() {
    if(!output_) return;
    // Destroying the owning stream closes its logical device and waits out
    // in-flight callbacks before any mixer data can be released.
    if(output_->stream) SDL_DestroyAudioStream(output_->stream);
    output_.reset();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

bool verifySound(std::ostream& report) {
    Mixer mixer;
    Block block{};
    SoundState state;
    state.driving = true;
    mixer.controls(state);
    for (int i = 0; i < 34; ++i) mixer.render(block);
    const double idle = rms(block);
    state.rpm = 6700;
    state.load = 1;
    state.speed = 64;
    state.slip = .3f;
    state.nearby[0]={1,Body::Sedan,2,3,32,32};
    state.trafficDistance = 2;
    state.trafficPan = .8f;
    state.trafficClosing = 32;
    mixer.controls(state);
    int maximum = 0;
    for (int i = 0; i < 34; ++i) {
        mixer.render(block);
        for (std::int16_t value : block) maximum = std::max(maximum, std::abs(int(value)));
    }
    const double accelerating = rms(block);
    const double stereo = stereoRms(block);

    state.engine = 0;
    mixer.controls(state);
    for (int i = 0; i < 34; ++i) mixer.render(block);
    const double effects = rms(block);
    state.mute = true;
    mixer.controls(state);
    for (int i = 0; i < 34; ++i) mixer.render(block);
    const double muted = rms(block);

    state = SoundState{};
    mixer.controls(state);
    for (int i = 0; i < 34; ++i) mixer.render(block);
    const double theme = rms(block);
    const bool levels = idle > .035 && accelerating > idle * 1.8 && accelerating > effects * 1.5
                     && stereo > .01 && muted == 0 && theme > .012 && maximum < 32767;
    report << (levels ? "PASS" : "FAIL") << " device-free audio mix"
           << " (idle=" << idle << ", rev=" << accelerating << ", engine off=" << effects
           << ", stereo delta=" << stereo << ", muted=" << muted << ", menu=" << theme
           << ", peak PCM=" << maximum << ")\n";

    SoundState baseline;
    baseline.driving = true;
    baseline.rpm = 5500;
    baseline.load = .72f;
    baseline.gear = 3;
    state = baseline;
    state.gear = 4;
    const double shift = eventRms(baseline, state);
    state = baseline;
    state.scoreEvent = 1;
    state.grade = PassGrade::Razor;
    const double chime = eventRms(baseline, state);
    state = baseline;
    state.impact = .86f;
    const double impact = eventRms(baseline, state);
    state = baseline;
    state.localHorn=state.horn = true;
    const double horn = eventRms(baseline, state);
    report << (horn>.05?"PASS ":"FAIL ") << "dual horn RMS delta " << horn << '\n';
    const bool cues = horn>.05 && shift > .05 && chime > .02 && impact > .06;
    report << (cues ? "PASS" : "FAIL") << " gearshift, close-pass and contact cues"
           << " (shift=" << shift << ", pass=" << chime << ", contact=" << impact << ")\n";
    const bool bank=engineBank()!=nullptr;
    report<<(bank?"PASS ":"FAIL ")<<"four-car recording bank\n";
    bool variants=bank;
    for(int v=0;v<4;++v){
        SoundState test=baseline;
        test.voice=Voice(v);
        auto other=test;
        other.voice=Voice((v+1)%4);
        double diff=eventRms(test,other);
        variants&=diff>.04;
        Mixer motor;
        int peak=0;
        for(int step=0;step<190;++step){
            test.rpm=1050+std::min(6800,step*60);
            test.load=step<125?1:0;
            test.gear=step<90?2:3;
            test.camera=step<118?Camera::Chase:Camera::Cockpit;
            motor.controls(test);motor.render(block);
            variants&=rms(block)>.009;
            for(auto sample:block)peak=std::max(peak,std::abs(int(sample)));
        }
        variants&=peak<32400;
    }
    report<<(variants?"PASS ":"FAIL ")<<"distinct voices, RPM sweeps, shifts, lift and cabin headroom\n";
    auto weather=baseline;
    weather.rain=1;weather.speed=52;baseline.speed=52;
    const bool wet=eventRms(baseline,weather)>.001;
    SoundState surround;
    surround.driving=true;surround.engine=0;
    auto balance=[&](float pan,bool peer){
        Mixer scene;
        auto test=surround;
        if(peer){
            test.peerGain[1]=1;test.peerRpm[1]=4000;test.peerPitch[1]=1;
            test.peerPan[1]=pan;test.peerHorn[1]=true;
        }else test.nearby[0]={3,Body::SUV,1,pan*3,33,30};
        scene.controls(test);
        for(int i=0;i<32;++i)scene.render(block);
        double l=0,r=0;
        for(size_t i=0;i<block.size();i+=2){
            l+=double(block[i])*block[i];r+=double(block[i+1])*block[i+1];
        }
        return pan>0?r>2*l:l>2*r;
    };
    Flyby pass;
    pass.locate({2,Body::Sedan,9,2,24,25});
    float toward=pass.frequency;
    pass.locate({2,Body::Sedan,-9,2,24,25});
    const bool spatial=wet&&toward>pass.frequency&&balance(-1,false)&&balance(1,false)
        &&balance(-1,true)&&balance(1,true);
    report<<(spatial?"PASS ":"FAIL ")<<"wet road, signed Doppler and left/right traffic and horns\n";
    baseline.classic=true;
    state=baseline;state.voice=Voice::Rally;state.rain=1;
    const bool fallback=eventRms(baseline,state)==0;
    report<<(fallback?"PASS ":"FAIL ")<<"Classic mix independent of new layers\n";
    bool split=true;
    for(bool classic:{false,true})for(int n=2;n<=4;++n){
        SoundScene scene;
        scene.count=n;
        for(int i=0;i<n;++i){
            auto& s=scene.seats[i];
            s.driving=true;s.classic=classic;s.voice=Voice(i);
            s.rpm=1800+950*i;s.load=.75f;s.speed=25;
            scene.pan[i]=i%2?.5f:-.5f;
        }
        auto renderScene=[](const SoundScene& input){
            auto bus=std::make_unique<SceneMixer>();
            Block result{};
            bus->controls(input);
            for(int j=0;j<24;++j)bus->render(result);
            return result;
        };
        auto reference=renderScene(scene);
        for(int seat=0;seat<n;++seat){
            auto changed=scene;
            changed.seats[seat].rpm+=1650;
            auto other=renderScene(changed);
            double delta=0;
            for(size_t i=0;i<other.size();++i){
                double diff=double(reference[i])-other[i];delta+=diff*diff;
                split&=std::abs(int(other[i]))<32767;
            }
            split&=std::sqrt(delta/other.size())>150;
        }
        for(auto& s:scene.seats)s.mute=true;
        split&=rms(renderScene(scene))==0;
    }
    report<<(split?"PASS ":"FAIL ")<<"independent engines for every seat, 2-4 local drivers, Classic and Dynamic, mute and headroom\n";
    return levels && cues && variants && spatial && fallback && split;
}

} // namespace median
