// 4 cars x 2 loads x 8 RPM bands. Each mono table contains sixteen
// four-stroke cycles in crank-angle space, with aligned firing harmonics.
// The same continuous clock drives all four corners of the current blend.
constexpr int cycleSamples=8192;
const std::int16_t* engineBank(){
    // Loaded once during Mixer construction, before opening the audio device.
    // Missing or malformed data falls back to the original synthetic voices.
    static const auto bank=[]{
        std::vector<std::int16_t> data;
        const char* root=SDL_GetBasePath();
        if(!root) return data;
        std::ifstream input(std::filesystem::u8path(root)/"assets"/"Motors.pcm",
                            std::ios::binary|std::ios::ate);
        constexpr auto bytes=64*cycleSamples*2;
        if(!input||input.tellg()!=bytes) return data;
        data.resize(64*cycleSamples);
        input.seekg(0);
        if(!input.read(reinterpret_cast<char*>(data.data()),bytes)) data.clear();
        return data;
    }();
    return bank.empty()?nullptr:bank.data();
}
float lerpAudio(float a,float b,float f){return a+(b-a)*f;}
struct Motor {
    float pos{},rpm{1050},load{},gain{},pan{},filter{},horn{},tone{},tone2{};
    float read(const std::int16_t* bank,Voice voice,float rev,float throttle){
        const float band=range(rev*.001f-1,0,7);
        const int base=std::min(6,int(band));
        pos+=rev*(cycleSamples*kSecond/(120*16));
        if(pos>=cycleSamples)pos-=cycleSamples;
        int a=int(pos),b=(a+1)&(cycleSamples-1);
        auto sample=[&](int n){
            auto p=bank+(int(voice)*16+n+base)*cycleSamples;
            return lerpAudio(p[a],p[b],pos-a)*(1.f/32768);
        };
        float x=band-base;
        float coast=lerpAudio(sample(0),sample(1),x);
        float power=lerpAudio(sample(8),sample(9),x);
        return lerpAudio(coast,power,throttle)*(1+.48f*x*(1-x)+.46f*throttle*(1-throttle));
    }
    float honk(const Oscillators& waves,bool on,Voice voice){
        follow(horn,on?1.f:0.f,on?.0035f:.00085f);
        if(horn<.00001f)return 0;
        constexpr float low[]={405,361,439,390},high[]={508,449,553,492};
        float a=nextPhase(tone,low[int(voice)]*(.985f+.015f*horn));
        float b=nextPhase(tone2,high[int(voice)]*(.985f+.015f*horn));
        return horn*.146f*(waves.sine(a)+.9f*waves.sine(b)+.44f*(waves.sine(2*a)+waves.sine(2*b))
            +.21f*waves.sine(3*a)+.12f*waves.sine(4*b));
    }
};
struct Flyby {
    unsigned id{};
    float wanted{},side{},frequency{},air{},level{},pan{},pitch{110},phase{},hiss{},body{},wind{},roll{};
    void locate(const RoadSource& car){
        id=car.id;
        float distance=std::sqrt(2.25f+car.gap*car.gap+car.side*car.side);
        float radial=car.closing*car.gap/distance;
        bool heavy=car.body==Body::Van||car.body==Body::BoxTruck;
        float base=(heavy?47.f:74.f)+(id%13)+car.speed*(heavy?.72f:1.04f);
        frequency=base*range(343/(343-radial),.76f,1.34f);
        air=unit(std::abs(car.closing)/37.f);
        wanted=unit(3.6f/distance-.09f)*(.37f+air*.63f)*(heavy?1.2f:1);
        side=car.side/distance;
    }
    void play(Stereo& mix,const Oscillators& waves,float noise,float cabin,float wet){
        if(!wanted&&level<.00001f)return;
        follow(level,wanted,.0018f);
        follow(pan,side,.0019f);
        follow(pitch,frequency,.002f);
        follow(wind,air,.0016f);
        float p=nextPhase(phase,pitch);
        float tread=follow(hiss,noise,.31f-.16f*cabin);
        float low=follow(body,noise,.048f);
        float wake=follow(roll,low,.016f);
        float sound=.076f*waves.sine(p)+.044f*waves.sine(2*p)+.024f*waves.sine(4*p+.23f)
            +(.16f+.17f*wind+.12f*wet)*(tread-low)+.38f*low+.52f*wind*wake;
        mix.pan(sound*level*(1-.46f*cabin),pan);
    }
};
struct WeatherEar {
    float air{},low{},hiss{},drip{},tire{},spray{};
    float road(float white,float speed,float cabin,float wet,float slip,float shoulder){
        float gust=follow(air,white,.182f-.103f*cabin);
        float rumble=follow(low,white,.016f);
        float rubber=follow(tire,white,.058f)-rumble;
        float mist=follow(hiss,white,.54f)-gust;
        if(white>.997f)drip=.52f+(white-.997f)*140;
        decay(drip,.994f);
        follow(spray,white,.29f);
        return speed*(speed*(.31f-.15f*cabin)*gust+(.32f+.11f*cabin)*rumble
            +(.27f+slip*.28f)*rubber+shoulder*(.41f*rumble+.15f*spray))
            +wet*((.027f+.12f*speed)*mist+drip*.13f*spray)*(1-.3f*cabin);
    }
};
struct DriveAudio {
    const std::int16_t* bank=engineBank();
    Motor local,peers[4];
    Flyby traffic[6];
    WeatherEar ears[2];
    float wet{},front{},side{},shelter{},boost{},turbine{},aspiration{},breath{},valve{},induction{},blip{};
    float fuzz{},wander{},idle{},pipe{},chassis{},trans{},skid{},rubber{},flap{},tick{},tickPhase{};
    float lastLoad{},lift{},tickHz{},thump{},grit{},metal{},shard{},body{},drift{},dust{};
    bool clicking{};
    unsigned cursor{};
    std::array<float,4096> reflection{};
    void update(const SoundState& state,bool running,int gear){
        for(auto& v:traffic)v.wanted=0;
        for(auto& c:state.nearby)if(c.id){
            Flyby* dst=nullptr;
            for(auto& v:traffic)if(v.id==c.id)dst=&v;
            if(!dst)for(auto& v:traffic)if(!v.wanted&&(!dst||v.level<dst->level))dst=&v;
            if(dst)dst->locate(c);
        }
        if(running&&state.driving&&!state.paused){
            if(state.gear<gear)blip=.84f;
            if(state.gear>gear)valve=std::max(valve,boost*.88f);
            if(lastLoad>.45f&&state.load<=.45f&&state.rpm>2900){
                valve=std::max(valve,boost);
                lift=unit((state.rpm-2600)/3600);
            }
            bool lit=state.indicator>=0&&state.indicator<.33f;
            if(lit!=clicking){tick=1;tickHz=lit?1280:920;tickPhase=0;}
            clicking=lit;
        }else{clicking=false;tick=valve=lift=blip=0;}
        lastLoad=state.load;
    }
    float motor(const Oscillators& waves,Voice voice,float rpm,float load,float cab,float cut,float white){
        constexpr float turbo[]={0,.34f,1,.78f};
        constexpr float tone[]={.27f,.14f,.23f,.33f};
        constexpr float gain[]={1.f,1.11f,.89f,1.02f};
        int i=int(voice);
        float fast=unit((rpm-1300)/5900);
        follow(wander,white,.0038f);
        float wobble=waves.sine(nextPhase(idle,3.2f+1.8f*wander));
        float rev=rpm*(1+(.0024f+.006f*(1-fast))*wobble+.039f*wander)+blip*255;
        float power=unit(load*(1-.91f*cut)+blip);
        float core=local.read(bank,voice,rev,power);
        // Intake and tailpipe arrive by different paths. Keep a low exhaust
        // component when a small microphone favoured the higher firing orders.
        float crank=local.pos*(16.f/cycleSamples);
        float low=waves.sine(crank*2+.06f)+.37f*waves.sine(crank+.19f);
        float rough=follow(fuzz,white,.17f);
        float exhaust=core*(1+.18f*rough);
        // Different exhaust paths, airbox rush and gearbox mesh. Throttle cut
        // changes the recorded layer as well as the available torque.
        float bass=follow(chassis,exhaust,.035f);
        float muffled=follow(pipe,exhaust,tone[i]*(1-.69f*cab));
        float note=(muffled*(1-.23f*front)+(.36f+.48f*cab)*bass+.22f*front*exhaust);
        constexpr float rumble[]={.034f,.107f,.042f,.062f};
        note+=low*rumble[i]*(.64f+.36f*power)*(1-.55f*front);
        float open=unit(fast*1.55f)*power*turbo[i];
        follow(boost,open,open>boost?.00012f:.00022f);
        float compressor=waves.sine(nextPhase(turbine,580+boost*1630+fast*280+rough*31));
        float rush=follow(aspiration,white,.42f)-follow(breath,white,.086f);
        float flutter=waves.sine(nextPhase(flap,12+valve*19));
        float air=boost*(.011f*compressor+.042f*rush)+valve*valve*(.23f+.09f*flutter)*rush;
        float intake=follow(induction,white,.24f)*(.026f+.082f*fast)*power*(1+.8f*core);
        float mesh=waves.sine(nextPhase(trans,rev*.263f+9*core));
        float whine=fast*mesh*(.004f+.007f*cab+.007f*(i==2))*(1-.45f*power);
        // Brief irregular combustion on a hot throttle lift.
        if(lift>.24f&&thump<.002f&&white>.99964f)thump=lift*(i==2?.26f:.14f);
        float overrun=thump*(follow(dust,white,.18f)+.35f*low);
        decay(thump,.9984f);decay(lift,.99987f);decay(valve,.99980f);decay(blip,.99962f);
        return gain[i]*note*(.39f+.23f*fast+.55f*power)*(1-.64f*cut)
            +whine+(overrun+air+intake)*(.8f+.45f*front-.36f*cab);
    }
};
