#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <atomic>
#include <memory>
#include <random>
#include <span>
#include <vector>
#include "sound_events.h"
#include "game/core/consts.h"
#include "game/model/game_settings.h"

class MusicMix {
public:
    static constexpr int rate=24000;
    static constexpr int frames=64*rate;
    static constexpr int beat=rate/2; // 120 BPM
    static constexpr int villageSongs=6,battleSongs=3;

    // Keep package validation strict even when a partial installation can play.
    using AssetPath=std::string (*)(const std::string&);
    bool load(unsigned first=0,AssetPath resolve=getAssetPath);
    bool playable() const;
    void render(std::span<Sint16> stereo,bool fighting,float volume,float effects=0,
                SoundMask sounds=0,float night=-1,bool inFactory=false,float awakeningTime=-1);

private:
    struct Buffer {
        std::shared_ptr<Uint8> bytes;
        bool load(const char* path,int channels,int length);
        float sample(int offset) const;
    };
    std::array<Buffer,villageSongs> village;
    std::array<Buffer,battleSongs> battle;
    std::minstd_rand shuffleSeed;
    std::array<int,villageSongs> order{};
    int available=0,played=0,current=0,following=0;
    int nextVillage();
    Buffer bank,actions,daytime,nighttime,factory,awakening;
    static constexpr int awakeningFrames=15*rate;
    int wakeCursor=0,lastWake=-1;
    float wakeGain=0;
    int factoryCursor=0;
    float factoryGain=0;
    bool factoryActive=false;
    int battleIndex=0,cursor=0,hold=0,blend=0;
    bool attack=false;
    float gain=0,fxGain=0,dayGain=0,nightGain=0;
    int outside=0;
    static constexpr int ambientFrames=16*rate;
    static constexpr int variants=3;
    static constexpr int firstAction=static_cast<int>(Sound::Wall);
    struct CueState { int cooldown=0,take=0; };
    struct Voice { int start=0,position=rate; float level=0; bool action=false; };
    std::array<CueState,static_cast<int>(Sound::Count)> cues{};
    std::array<Voice,16> voices{};
    void trigger(SoundMask sounds,int elapsed);
};

class GameMusic {
public:
    struct Output {
        SDL_AudioDeviceID id;
        std::string name;
        int occurrence=0;
    };
    void prepare();
    bool start(const GameSettings& settings);
    bool refreshOutputs(const GameSettings& settings);
    bool selectOutput(int index,GameSettings& settings);
    const std::vector<Output>& outputs() const { return choices; }
    int activeOutput() const;
    void update(bool fighting,const GameSettings& settings,SoundMask sounds=0,float night=-1,bool inFactory=false,
                float awakeningTime=-1);

private:
    std::vector<Output> choices;
    SDL_AudioDeviceID active=0;
    bool openOutput(SDL_AudioDeviceID id);
    // Only the audio thread touches the mixer after playback starts.
    MusicMix mix;
    std::atomic<bool> combat{false};
    std::atomic<bool> inWorks{false};
    std::atomic<float> volume{0},effects{0},night{-1},wakeTime{-1};
    std::atomic<SoundMask> pending{0};
    static void SDLCALL supply(void* self,SDL_AudioStream* stream,int requested,int);
    std::unique_ptr<SDL_AudioStream,decltype(&SDL_DestroyAudioStream)> device{nullptr,SDL_DestroyAudioStream};
};
