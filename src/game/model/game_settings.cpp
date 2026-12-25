#include "game_settings.h"
#include <algorithm>
#include <fstream>

namespace {
bool available(SDL_Scancode code) {
    // The arrows move the hero. Menu and village commands keep their own keys.
    if (code<SDL_SCANCODE_A || code>SDL_SCANCODE_0) return false;
    return code!=SDL_SCANCODE_B && code!=SDL_SCANCODE_K && code!=SDL_SCANCODE_G &&
           code!=SDL_SCANCODE_M && code!=SDL_SCANCODE_J;
}
}

bool GameSettings::bind(int direction,SDL_Scancode code) {
    if (direction<0 || direction>=4 || !available(code)) return false;
    const auto old=std::find(camera.begin(),camera.end(),code);
    if (old!=camera.end()) *old=camera[direction];
    camera[direction]=code;
    return true;
}

bool GameSettings::load(const std::filesystem::path& directory) {
    if (directory.empty()) return false;
    std::ifstream in(directory/"settings.txt");
    std::string version;
    GameSettings loaded;
    int qualityIndex;
    if (!(in>>version>>qualityIndex>>loaded.fps) || version!="SETTINGS1" ||
        qualityIndex<Economy || qualityIndex>High ||
        (loaded.fps!=30 && loaded.fps!=60 && loaded.fps!=120 && loaded.fps!=0)) return false;
    loaded.quality=static_cast<Quality>(qualityIndex);
    for (auto& level:loaded.volume)
        if (!(in>>level) || level<0 || level>100) return false;
    for (int i=0;i<4;++i) {
        int value;
        if (!(in>>value) || value<SDL_SCANCODE_A || value>SDL_SCANCODE_0) return false;
        const auto code=static_cast<SDL_Scancode>(value);
        const auto end=loaded.camera.begin()+i;
        if (!available(code) || std::find(loaded.camera.begin(),end,code)!=end) return false;
        loaded.camera[i]=code;
    }
    if (!(in>>std::ws).eof()) return false;
    *this=loaded;
    return true;
}

bool GameSettings::save(const std::filesystem::path& directory) const {
    if (directory.empty()) return false;
    const auto temp=directory/"settings.tmp";
    std::ofstream out(temp);
    out<<"SETTINGS1 "<<quality<<' '<<fps;
    for (auto level:volume) out<<' '<<level;
    for (auto code:camera) out<<' '<<int(code);
    out<<'\n';
    out.close();
    if (!out) return false;
    std::error_code error;
    std::filesystem::rename(temp,directory/"settings.txt",error);
    return !error;
}
