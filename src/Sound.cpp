#include "Sound.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <ostream>

namespace median {
namespace {

constexpr int kSampleRate = 48000;
constexpr float kSecond = 1.0f / kSampleRate;
constexpr int kBlockFrames = 576;
constexpr int kBlockCount = 5;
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

class Mixer {
public:
    void controls(const SoundState& state);
    void render(Block& block);

private:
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

    unsigned songFrame_{};
    std::array<float, 4> padPhase_{}, padFrequency_{};
    float arpPhase_{}, arpFrequency_{}, arpEnvelope_{};
};

void Mixer::controls(const SoundState& state) {
    targets_ = state;
    targets_.rpm = range(state.rpm, 700, 9400);
    targets_.load = unit(state.load);
    targets_.speed = range(state.speed, 0, 120);
    targets_.slip = unit(std::abs(state.slip));
    targets_.engine = unit(state.engine);
    targets_.trafficPan = range(state.trafficPan, -1, 1);
    targets_.trafficClosing = range(state.trafficClosing, 0, 90);
    targets_.trafficDistance = std::isfinite(state.trafficDistance) ? state.trafficDistance : 100.0f;
    wantedRun_ = state.driving && !state.paused ? 1.0f : 0.0f;
    wantedMusic_ = wantedRun_ > 0 ? 0.0f : (state.paused ? .64f : 1.0f);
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
        click_ = 1;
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
    mix.centre(squeal * skid * .23f * density * (1 - .37f * cabin));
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
    return cue + knock + crush + waves_.sine(click) * click_ * .073f;
}

void Mixer::music(Stereo& mix, float level) {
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

void Mixer::render(Block& block) {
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
            mix.centre(.19f*hornLevel_*brass*(1-.22f*cabin_));
        }
        roadTone(mix, speed_, slip_, cabin_, whiten, amount_);
        const float passing = trafficTone(whiten);
        mix.pan(passing * trafficGain_ * amount_ * (1 - .47f * cabin_), trafficPan_);
        mix.centre(events(whiten, passing));
        if (menu_ > .001f) music(mix, menu_);

        block[frame * 2] = pcm(mix.left * master_);
        block[frame * 2 + 1] = pcm(mix.right * master_);
    }
}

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
    struct Chunk {
        Block samples{};
        WAVEHDR header{};
        bool prepared{};
    };
    Mixer mixer;
    HWAVEOUT device{};
    HANDLE finishedBlock{}, stopping{}, thread{};
    SRWLOCK controlsLock = SRWLOCK_INIT;
    SoundState latest;
    std::array<Chunk, kBlockCount> chunks{};
    std::size_t next{};

    static DWORD WINAPI play(void* context);
};

DWORD WINAPI Sound::Output::play(void* context) {
    auto& output = *static_cast<Output*>(context);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    const HANDLE events[] = {output.stopping, output.finishedBlock};
    for (;;) {
        AcquireSRWLockShared(&output.controlsLock);
        const SoundState state = output.latest;
        ReleaseSRWLockShared(&output.controlsLock);
        output.mixer.controls(state);

        for (int submitted = 0; submitted < kBlockCount; ++submitted) {
            auto& chunk = output.chunks[output.next];
            // WinMM clears WHDR_INQUEUE when playback releases this buffer.
            const auto* flags = static_cast<volatile const DWORD*>(&chunk.header.dwFlags);
            if (*flags & WHDR_INQUEUE) break;
            output.mixer.render(chunk.samples);
            if (waveOutWrite(output.device, &chunk.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
                return 1;
            output.next = (output.next + 1) % output.chunks.size();
        }
        if (WaitForMultipleObjects(2, events, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) return 0;
    }
}

Sound::Sound() = default;
Sound::~Sound() { shutdown(); }

bool Sound::init() {
    if (output_) return true;
    output_ = std::make_unique<Output>();
    output_->finishedBlock = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    output_->stopping = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    output_->latest.mute = true;
    if (!output_->finishedBlock || !output_->stopping) {
        shutdown();
        return false;
    }
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = kSampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = format.nChannels * (format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveOutOpen(&output_->device, WAVE_MAPPER, &format,
                    reinterpret_cast<DWORD_PTR>(output_->finishedBlock), 0, CALLBACK_EVENT)
            != MMSYSERR_NOERROR) {
        shutdown();
        return false;
    }

    for (auto& chunk : output_->chunks) {
        chunk.header.lpData = reinterpret_cast<char*>(chunk.samples.data());
        chunk.header.dwBufferLength = static_cast<DWORD>(chunk.samples.size() * sizeof(std::int16_t));
        if (waveOutPrepareHeader(output_->device, &chunk.header, sizeof(WAVEHDR))
                != MMSYSERR_NOERROR) {
            shutdown();
            return false;
        }
        chunk.prepared = true;
    }
    output_->thread = CreateThread(nullptr, 0, Output::play, output_.get(), 0, nullptr);
    if (!output_->thread) {
        shutdown();
        return false;
    }
    return true;
}

void Sound::update(const SoundState& state) {
    if (!output_) return;
    Output& output = *output_;
    if (!TryAcquireSRWLockExclusive(&output.controlsLock)) return;
    output.latest = state;
    ReleaseSRWLockExclusive(&output.controlsLock);
}

void Sound::shutdown() {
    if (!output_) return;
    if (output_->thread) {
        SetEvent(output_->stopping);
        WaitForSingleObject(output_->thread, INFINITE);
        CloseHandle(output_->thread);
    }
    if (output_->device) {
        waveOutReset(output_->device);
        for (auto& chunk : output_->chunks) {
            if (chunk.prepared)
                waveOutUnprepareHeader(output_->device, &chunk.header, sizeof(WAVEHDR));
        }
        waveOutClose(output_->device);
    }
    if (output_->finishedBlock) CloseHandle(output_->finishedBlock);
    if (output_->stopping) CloseHandle(output_->stopping);
    output_.reset();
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
    state.horn = true;
    const double horn = eventRms(baseline, state);
    report << (horn>.05?"PASS ":"FAIL ") << "dual horn RMS delta " << horn << '\n';
    const bool cues = horn>.05 && shift > .05 && chime > .02 && impact > .06;
    report << (cues ? "PASS" : "FAIL") << " gearshift, close-pass and contact cues"
           << " (shift=" << shift << ", pass=" << chime << ", contact=" << impact << ")\n";
    return levels && cues;
}

} // namespace median
