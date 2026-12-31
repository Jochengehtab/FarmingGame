#include "game_music.h"
#include <algorithm>
#include <cmath>

bool MusicMix::Buffer::load(const char* path,int channels,int length) {
    SDL_AudioSpec format{};
    Uint8* data=nullptr;
    Uint32 size=0;
    bytes.reset();
    if (!SDL_LoadWAV(path,&format,&data,&size)) return false;
    if (format.format!=SDL_AUDIO_S16LE || format.freq!=rate || format.channels!=channels ||
        size!=length*channels*sizeof(Sint16)) {
        SDL_free(data);
        return SDL_SetError("Invalid audio format or length in %s",path);
    }
    bytes.reset(data,SDL_free);
    return true;
}

float MusicMix::Buffer::sample(int offset) const {
    if (!bytes) return 0;
    Uint16 value;
    SDL_memcpy(&value,bytes.get()+offset*sizeof(value),sizeof(value));
    return static_cast<Sint16>(SDL_Swap16LE(value));
}

bool MusicMix::load(unsigned first,AssetPath resolve) {
    battleIndex=first%battleSongs;
    bool complete=true;
    const auto read=[&](Buffer& buffer,const char* path,int channels,int length) {
        if (buffer.load(resolve(path).c_str(),channels,length)) return;
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO,"Skipping %s: %s",path,SDL_GetError());
        complete=false;
    };
    read(village[0],"assets/morgentau.wav",2,frames);
    read(village[1],"assets/apfelmarkt.wav",2,frames);
    read(village[2],"assets/gluehmoos.wav",2,frames);
    read(village[3],"assets/weidenpfad.wav",2,frames);
    read(village[4],"assets/muehlrad.wav",2,frames);
    read(village[5],"assets/sternfaehre.wav",2,frames);
    read(battle[0],"assets/glutwacht.wav",2,frames);
    read(battle[1],"assets/feldwacht.wav",2,frames);
    read(battle[2],"assets/kesselfeuer.wav",2,frames);
    read(factory,"assets/werk_null.wav",2,frames);
    read(awakening,"assets/erwachen.wav",2,awakeningFrames);
    read(daytime,"assets/hainluft.wav",2,ambientFrames);
    read(nighttime,"assets/nachtluft.wav",2,ambientFrames);
    read(bank,"assets/dorfklaenge.wav",1,rate*variants*firstAction);
    read(actions,"assets/aktionsklaenge.wav",1,rate*variants*(int(cues.size())-firstAction));

    // Keep only installed village themes in the shuffle. A missing file
    // must not give another theme two slots in the same round.
    available=played=0;
    shuffleSeed.seed(first);
    for (int i=0;i<villageSongs;++i) {
        const int index=(first%villageSongs+i)%villageSongs;
        if (village[index].bytes) order[available++]=index;
    }
    if (available>1) std::shuffle(order.begin()+1,order.begin()+available,shuffleSeed);
    current=following=nextVillage();
    for (int i=0;i<battleSongs;++i) {
        for (int j=1;!battle[i].bytes && j<battleSongs;++j)
            battle[i]=battle[(i+j)%battleSongs];
    }
    return complete;
}

int MusicMix::nextVillage() {
    if (!available) return 0;
    if (played==available) {
        std::shuffle(order.begin(),order.begin()+available,shuffleSeed);
        if (available>1 && order.front()==current) std::swap(order[0],order[1]);
        played=0;
    }
    return order[played++];
}

bool MusicMix::playable() const {
    return available || battle[0].bytes || bank.bytes || actions.bytes ||
           daytime.bytes || nighttime.bytes || factory.bytes || awakening.bytes;
}

void MusicMix::trigger(SoundMask sounds,int elapsed) {
    // Limit each kind independently so a crowd can't drown out a single command.
    struct Level { float gain; int intervalMs; };
    static constexpr Level levels[]={
        {.23f,55}, {.17f,120}, {.31f,170}, {.33f,120}, {.44f,300}, {.22f,245}, // UI and movement
        {.33f,150}, {.46f,115}, {.37f,260}, {.66f,300}, // combat
        {.34f,170}, {.32f,170}, {.47f,225}, {.43f,200}, {.29f,260}, {.26f,90}, // village
        {.40f,120}, {.47f,205}, {.46f,210}, {.23f,235}, {.33f,320}, {.47f,370}, {.40f,290}, {.20f,75}, // work
        {.33f,145}, {.35f,185}, {.34f,180}, {.32f,175}, {.37f,225}, {.34f,180}, {.36f,180}, {.42f,330}, // weapons
        {.29f,190}, {.35f,140}, {.47f,420}, {.29f,265}, {.48f,950}, {.51f,545}, {.20f,850}, {.26f,150}, // battle & trade
        {.40f,600}, {.40f,500}, {.27f,260}, {.33f,500}, {.39f,620}, {.44f,900}, {.18f,750}, {.37f,225}, // travel & story
        {.38f,250}, {.57f,700}, // hairline cracks, chamber rupture
        {.61f,120}, {.41f,290}, {.56f,240}, {.56f,180}, {.32f,600}, // scan, servo, miss, grip, seal
        {.58f,700}, {.44f,300}, {.44f,600}, {.40f,350}, {.41f,380} // roll, arc, tape, joint, engine
    };
    static_assert(std::size(levels)==static_cast<int>(Sound::Count));
    for (std::size_t n=0;n<cues.size();++n) {
        auto& state=cues[n];
        if ((sounds & cue(Sound(n))) && !state.cooldown) {
            const bool action=n>=firstAction;
            if (!(action ? actions : bank).bytes) continue;
            const int index=int(n)-(action ? firstAction : 0);
            // Reuse a finished slot first, otherwise replace the oldest tail.
            auto& voice=*std::max_element(voices.begin(),voices.end(),
                [](auto a,auto b){ return a.position<b.position; });
            voice={(index*variants+state.take)*rate,0,levels[n].gain,action};
            state.take=(state.take+1)%variants;
            state.cooldown=rate*levels[n].intervalMs/1000;
        }
        state.cooldown=std::max(0,state.cooldown-elapsed);
    }
}

void MusicMix::render(std::span<Sint16> stereo,bool fighting,float volume,float effects,
                      SoundMask sounds,float night,bool inFactory,float awakeningTime) {
    constexpr int fade=4*beat;
    // Let the audio clock run between video frames. If the scene stalls,
    // fade to rest before seeking on the next update, never on a live sample.
    // Use the dark Works Zero theme from the first shot. The older opening
    // is a fallback for installations missing the full track.
    const auto& opening=factory.bytes ? factory : awakening;
    const bool waking=inFactory && opening.bytes && awakeningTime>=0 && awakeningTime<awakeningFrames/float(rate);
    const int shot=waking ? int(awakeningTime*rate) : -1;
    if (waking && lastWake<0) {
        wakeCursor=shot;
        wakeGain=0;
    }
    if (!waking && lastWake>=0 && factory.bytes) {
        // Continue at the next audio sample even if the player skips the shot.
        factoryCursor=wakeCursor;
        wakeGain=0;
    }
    const bool advanced=shot!=lastWake;
    if (waking && advanced && wakeGain==0) wakeCursor=shot;
    const bool synced=waking && (advanced || wakeGain>0) && std::abs(wakeCursor-shot)<=rate/8;
    lastWake=shot;
    // Drop out on pause and allow the fallback cue to ring out on exit.
    const float release=waking ? 1.f/480 : wakeCursor<13*rate ? 1.f/3600 : 1.f/19200;
    const bool works=inFactory && (factory.bytes || waking);
    const float worksStep=works ? (waking ? 1.f/120 : 1.f/4800) : -1.f/24000;
    if (works && !factoryActive && !waking) factoryCursor=24*rate;
    factoryActive=works;
    trigger(effects>0 ? sounds : 0,int(stereo.size()/2));
    const float dusk=std::clamp(night,0.f,1.f);
    const float dayTarget=night<0 ? 0 : 1-dusk;
    for (std::size_t i=0;i+1<stereo.size();i+=2) {
        // Start on an eighth note. Bridge pauses between blows, then release
        // over a full bar. A new attack reverses the fade from its current gain.
        if (fighting) hold=6*beat;
        if (cursor%(beat/2)==0) attack=hold>0;
        if (hold>0 && !fighting) --hold;
        blend=std::clamp(blend+(attack?2:-1),0,fade);
        gain+=std::clamp(volume-gain,-1.f/1200,1.f/1200);
        fxGain+=std::clamp(effects-fxGain,-1.f/480,1.f/480);
        dayGain+=std::clamp(dayTarget-dayGain,-1.f/12000,1.f/12000);
        nightGain+=std::clamp(dusk-nightGain,-1.f/12000,1.f/12000);
        factoryGain=std::clamp(factoryGain+worksStep,0.f,1.f);
        wakeGain=std::clamp(wakeGain+(synced ? 1.f/480 : -release),0.f,1.f);

        float foley=0;
        for (auto& voice:voices) {
            if (voice.position>=rate) continue;
            if (fxGain==0) voice.position=rate;
            else foley+=(voice.action ? actions : bank).sample(voice.start+voice.position++)*voice.level;
        }

        const float t=float(blend)/fade;
        const float smooth=t*t*(3-2*t);
        const float calm=.64f*std::sqrt(1-smooth);
        const float action=.89f*std::sqrt(smooth);
        // Pick once at the start of the overlap, even across audio callbacks.
        // A siege keeps its own rotation without using up unheard village themes.
        const int into=cursor-(frames-fade);
        if (into==0) following=blend==fade ? current : nextVillage();
        const float next=float(std::max(0,into))/fade;
        for (int ch=0;ch<2;++ch) {
            const auto bar=[&](int theme,int fight,int pos) {
                const auto& combat=battle[fight].bytes ? battle[fight] : village[theme];
                return calm*village[theme].sample(pos*2+ch)+action*combat.sample(pos*2+ch);
            };
            float music=bar(current,battleIndex,cursor);
            if (into>=0) music=std::sqrt(1-next)*music+std::sqrt(next)*bar(following,(battleIndex+1)%battleSongs,into);
            if (factoryGain>0) {
                float hall=waking ? 0.f : (1-wakeGain)*factory.sample(factoryCursor*2+ch);
                if (wakeGain>0 && wakeCursor<awakeningFrames)
                    hall+=wakeGain*opening.sample(wakeCursor*2+ch);
                music=std::lerp(music,.76f*hall,factoryGain);
            }
            const int index=outside*2+ch;
            const float air=.24f*(dayGain*daytime.sample(index)+nightGain*nighttime.sample(index));
            float value=gain*music+fxGain*(foley+air);
            // Soft knee only on loud coincident transients.
            if (std::abs(value)>26000)
                value=std::copysign(26000+6760*std::tanh((std::abs(value)-26000)/6760),value);
            stereo[i+ch]=static_cast<Sint16>(value);
        }
        if (++outside==ambientFrames) outside=0;
        if (wakeGain>0 && wakeCursor<awakeningFrames) ++wakeCursor;
        if (factoryGain>0 && !waking && ++factoryCursor==frames) factoryCursor=0;
        if (++cursor==frames) {
            current=following;
            battleIndex=(battleIndex+1)%battleSongs;
            cursor=fade;
        }
    }
}

void GameMusic::prepare() {
    if (!mix.playable()) mix.load(static_cast<unsigned>(SDL_GetPerformanceCounter()));
}

bool GameMusic::start(const GameSettings& settings) {
    update(false,settings);
    return refreshOutputs(settings);
}

int GameMusic::activeOutput() const {
    for (int i=0;i<int(choices.size());++i) if (choices[i].id==active) return i;
    return -1;
}

bool GameMusic::refreshOutputs(const GameSettings& settings) {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    choices.clear();
    const auto* name=SDL_GetAudioDeviceName(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
    choices.push_back({SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,name ? name : ""});
    int count=0;
    auto* ids=SDL_GetAudioPlaybackDevices(&count);
    for (int i=0;ids && i<count;++i) {
        const auto* label=SDL_GetAudioDeviceName(ids[i]);
        if (label && *label) choices.push_back({ids[i],label});
    }
    SDL_free(ids);
    std::sort(choices.begin()+1,choices.end(),[](const Output& a,const Output& b) {
        return a.name==b.name ? a.id<b.id : a.name<b.name;
    });
    auto wanted=SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    for (int i=1;i<int(choices.size());++i) {
        auto& option=choices[i];
        if (i>1 && option.name==choices[i-1].name) option.occurrence=choices[i-1].occurrence+1;
        if (option.name==settings.audioDevice && option.occurrence==settings.audioOccurrence)
            wanted=option.id;
    }
    prepare();
    if (!mix.playable()) return SDL_SetError("No playable audio assets found");
    // Keep the preference while unplugged, and return to it on reconnect.
    if (activeOutput()<0 || (active==SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK && !name)) {
        device.reset();
        active=0;
    }
    if (openOutput(wanted)) return true;
    if (wanted!=SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK && openOutput(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK)) return true;
    return device!=nullptr;
}

bool GameMusic::openOutput(SDL_AudioDeviceID id) {
    if (device && active==id) return true;
    const SDL_AudioSpec format{SDL_AUDIO_S16,2,MusicMix::rate};
    // SDL opens the replacement paused. Never let two callbacks advance the same mix.
    decltype(device) next(SDL_OpenAudioDeviceStream(id,&format,supply,this),SDL_DestroyAudioStream);
    if (!next) return false;
    if (device && !SDL_PauseAudioStreamDevice(device.get())) {
        device.reset();
        active=0;
    }
    if (!SDL_ResumeAudioStreamDevice(next.get())) {
        if (device && !SDL_ResumeAudioStreamDevice(device.get())) {
            device.reset();
            active=0;
        }
        return false;
    }
    device.swap(next);
    active=id;
    return true;
}

bool GameMusic::selectOutput(int index,GameSettings& settings) {
    if (index<0 || index>=int(choices.size()) || !mix.playable()) return false;
    const auto& choice=choices[index];
    if (!openOutput(choice.id)) return false;
    settings.audioDevice=index ? choice.name : "";
    settings.audioOccurrence=choice.occurrence;
    return true;
}

void GameMusic::update(bool fighting,const GameSettings& settings,SoundMask sounds,float nightLevel,bool inFactory,
                       float awakeningTime) {
    combat.store(fighting,std::memory_order_relaxed);
    wakeTime.store(awakeningTime,std::memory_order_relaxed);
    inWorks.store(inFactory,std::memory_order_relaxed);
    volume.store(settings.musicVolume(),std::memory_order_relaxed);
    effects.store(settings.effectsVolume(),std::memory_order_relaxed);
    night.store(nightLevel,std::memory_order_relaxed);
    if (sounds && settings.effectsVolume()>0) pending.fetch_or(sounds);
}

void SDLCALL GameMusic::supply(void* self,SDL_AudioStream* stream,int requested,int) {
    auto& music=*static_cast<GameMusic*>(self);
    std::array<Sint16,1024> samples;
    while (requested>0) {
        const int count=std::min(512,1+(requested-1)/4);
        const auto sounds=music.pending.exchange(0);
        music.mix.render(std::span(samples).first(2*count),music.combat.load(std::memory_order_relaxed),
                         music.volume.load(std::memory_order_relaxed),music.effects.load(std::memory_order_relaxed),
                         sounds,music.night.load(std::memory_order_relaxed),music.inWorks.load(std::memory_order_relaxed),
                         music.wakeTime.load(std::memory_order_relaxed));
        if (!SDL_PutAudioStreamData(stream,samples.data(),count*4)) return;
        requested-=count*4;
    }
}
