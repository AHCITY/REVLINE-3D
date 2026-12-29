#pragma once
#include <SDL3/SDL.h>
#include <string>

namespace revicon {
#ifdef __linux__
inline void identify(bool manager){
    SDL_SetHint(SDL_HINT_APP_ID,manager?"io.github.ahcity.RevlineManager":"io.github.ahcity.Revline");
}
inline void apply(SDL_Window* window,bool manager){
    const auto base=SDL_GetBasePath();
    if(!base)return;
    const std::string file=std::string(base)+(manager?"assets/RevlineManager.png":"assets/Revline.png");
    if(auto* surface=SDL_LoadPNG(file.c_str())){
        if(!SDL_SetWindowIcon(window,surface))SDL_Log("Window icon unavailable: %s",SDL_GetError());
        SDL_DestroySurface(surface);
    }else SDL_Log("Icon load failed: %s",SDL_GetError());
}
#else
inline void identify(bool){}
inline void apply(SDL_Window*,bool){}
#endif
}
