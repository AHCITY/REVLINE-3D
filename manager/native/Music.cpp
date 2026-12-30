#include "Library.h"
#include <SDL3/SDL.h>
#include <memory>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../../third_party/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "../../third_party/dr_flac.h"
#define STB_VORBIS_NO_STDIO
#include <stb_vorbis.c>

namespace manager {
// Decode off the playback thread. Cache signed stereo PCM so the game needs no codecs.
std::string decodeMusic(const std::string& file){
    constexpr int limit=360;
    const auto* data=reinterpret_cast<const unsigned char*>(file.data());
    const int size=int(file.size());
    auto convert=[&](int rate,int channels,SDL_AudioFormat format,const void* pcm,int bytes){
        require(rate>=8000&&rate<=96000&&(channels==1||channels==2)&&bytes>0&&
            bytes<=rate*channels*SDL_AUDIO_BYTESIZE(format)*limit,"Use a mono or stereo track up to six minutes.");
        SDL_AudioSpec src{format,channels,rate},dst{SDL_AUDIO_S16,2,48000};
        Uint8* out=nullptr;int length=0;
        require(SDL_ConvertAudioSamples(&src,(const Uint8*)pcm,bytes,&dst,&out,&length),"Unsupported audio format.");
        std::unique_ptr<Uint8,decltype(&SDL_free)> owner(out,SDL_free);
        require(length>0&&length<=48000*4*limit,"Empty or oversized audio.");
        return std::string((char*)out,length);
    };
    if(file.compare(0,4,"RIFF")==0){
        SDL_AudioSpec spec{};Uint8* buf=nullptr;Uint32 bytes=0;
        require(SDL_LoadWAV_IO(SDL_IOFromConstMem(data,size),true,&spec,&buf,&bytes),"Unreadable WAV.");
        std::unique_ptr<Uint8,decltype(&SDL_free)> owner(buf,SDL_free);
        return convert(spec.freq,spec.channels,spec.format,buf,int(bytes));
    }
    auto stream=[&](int rate,int channels,auto read){
        require(rate>=8000&&rate<=96000&&(channels==1||channels==2),"Use mono or stereo audio at 8 to 96 kHz.");
        std::vector<short> pcm;
        short block[8192];
        while(int frames=read(block,4096)){
            require(frames>0&&frames<=4096&&pcm.size()+frames*channels<=size_t(rate*channels*limit),"Use a track up to six minutes.");
            pcm.insert(pcm.end(),block,block+frames*channels);
        }
        return convert(rate,channels,SDL_AUDIO_S16,pcm.data(),int(pcm.size()*2));
    };
    if(file.compare(0,4,"OggS")==0){
        std::unique_ptr<stb_vorbis,decltype(&stb_vorbis_close)> f(stb_vorbis_open_memory(data,size,nullptr,nullptr),stb_vorbis_close);
        require(bool(f),"Expected OGG Vorbis audio.");
        auto info=stb_vorbis_get_info(f.get());
        return stream(info.sample_rate,info.channels,[&](short* b,int n){return stb_vorbis_get_samples_short_interleaved(f.get(),info.channels,b,n*info.channels);});
    }
    if(file.compare(0,4,"fLaC")==0){
        std::unique_ptr<drflac,decltype(&drflac_close)> f(drflac_open_memory(data,size,nullptr),drflac_close);
        require(bool(f),"Unreadable FLAC.");
        return stream(f->sampleRate,f->channels,[&](short* b,int n){return int(drflac_read_pcm_frames_s16(f.get(),n,b));});
    }
    drmp3 mp{};
    require(drmp3_init_memory(&mp,data,size,nullptr),"Choose a valid MP3, WAV, OGG Vorbis or FLAC file.");
    std::unique_ptr<drmp3,decltype(&drmp3_uninit)> close(&mp,drmp3_uninit);
    return stream(mp.sampleRate,mp.channels,[&](short* b,int n){return int(drmp3_read_pcm_frames_s16(&mp,n,b));});
}
}
