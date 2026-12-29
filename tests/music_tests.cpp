#include "game/audio/game_music.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

static void check(bool ok,const char* why) {
    if (!ok) {
        std::fprintf(stderr,"%s: %s\n",why,SDL_GetError());
        std::exit(1);
    }
}

static void checkTheme(const char* path,std::span<const Sint16> clip,int second,float gain,int frames=MusicMix::frames,
                       std::size_t skip=0) {
    SDL_AudioSpec format{};
    Uint8* data=nullptr;
    Uint32 size=0;
    check(SDL_LoadWAV(getAssetPath(path).c_str(),&format,&data,&size),path);
    check(size==frames*4u && format.format==SDL_AUDIO_S16LE && format.freq==MusicMix::rate &&
          format.channels==2 && second>=0 && second*2*MusicMix::rate+clip.size()<=size/2,"Full stereo theme");
    const auto* source=reinterpret_cast<const Uint16*>(data)+second*2*MusicMix::rate;
    bool audible=false;
    for (std::size_t i=skip;i<clip.size();++i) {
        const auto sample=static_cast<Sint16>(SDL_Swap16LE(source[i]));
        check(std::abs(clip[i]-gain*sample)<=1.f,path);
        audible|=std::abs(clip[i])>100;
    }
    SDL_free(data);
    check(audible,"Theme contains audible samples");
}

static void checkSoundtrack() {
    constexpr const char* pairs[][2]={
        {"assets/morgentau.wav","assets/glutwacht.wav"},
        {"assets/apfelmarkt.wav","assets/feldwacht.wav"},
        {"assets/gluehmoos.wav","assets/kesselfeuer.wav"},
        {"assets/weidenpfad.wav","assets/glutwacht.wav"},
        {"assets/muehlrad.wav","assets/feldwacht.wav"},
        {"assets/sternfaehre.wav","assets/kesselfeuer.wav"}
    };
    static_assert(std::size(pairs)==MusicMix::villageSongs);
    std::vector<Sint16> clip(2*MusicMix::rate);
    for (int i=0;i<MusicMix::villageSongs;++i) {
        MusicMix mix;
        check(mix.load(i) && mix.playable(),"Load each opening arrangement");
        for (int second=0;second<=10;++second) {
            mix.render(clip,second>=2 && second<5,1);
            if (second==1 || second==10) checkTheme(pairs[i][0],clip,second,.64f);
            if (second==4) checkTheme(pairs[i][1],clip,second,.89f);
        }
    }

    // Keep an entire siege in the battle arrangements, including all three overlaps.
    MusicMix siege;
    check(siege.load(),"Load music for a long siege");
    for (int second=0;second<195;++second) {
        siege.render(clip,second<189,1);
        if (second==64 || second==126 || second==188)
            checkTheme(pairs[second==64?1:second==126?2:0][1],clip,2,.89f);
        if (second>0 && second<189) {
            double energy=0;
            for (auto v:clip) energy+=double(v)*v;
            check(energy>clip.size()*500.*500.,"No dropouts while a raid is active");
        }
    }
    checkTheme(pairs[0][0],clip,8,.64f);

    MusicMix factory;
    check(factory.load(),"Load the Works Zero theme");
    auto outside=factory;
    auto villageClip=clip;
    factory.render(clip,false,1);
    for (int second=0;second<66;++second) {
        factory.render(clip,false,1,0,0,-1,true);
        if (second==1 || second==65) checkTheme("assets/werk_null.wav",clip,25,.76f);
    }
    factory.render(clip,false,1);
    factory.render(clip,false,1);
    for (int second=0;second<69;++second) outside.render(villageClip,false,1);
    check(std::equal(clip.begin(),clip.end(),villageClip.begin(),[](int a,int b){return std::abs(a-b)<=1;}),
          "Leaving the factory rejoins the shuffled village music in phase");
    factory.render(clip,false,1,0,0,-1,true);
    factory.render(clip,false,1,0,0,-1,true);
    checkTheme("assets/werk_null.wav",clip,25,.76f);

    // The opening follows the shot even after a long time in the menu.
    factory.render(clip,false,1);
    for (int second=0;second<14;++second) {
        // Audio requests up to 512 stereo frames while the screen updates at 30 Hz.
        constexpr int perFrame=MusicMix::rate/30;
        for (int offset=0;offset<MusicMix::rate;offset+=512) {
            const auto part=std::span(clip).subspan(2*offset,2*std::min(512,MusicMix::rate-offset));
            factory.render(part,false,1,0,0,-1,true,second+float(offset/perFrame)/30);
        }
        if (second==0)
            checkTheme("assets/werk_null.wav",std::span(clip).first(2048),0,.76f,MusicMix::frames,2*480);
        if (second==3 || second==4 || second==13)
            checkTheme("assets/werk_null.wav",clip,second,.76f);
    }
    factory.render(clip,false,1,0,0,-1,true);
    factory.render(clip,false,1,0,0,-1,true);
    checkTheme("assets/werk_null.wav",clip,15,.76f);

    factory.render(clip,false,1);
    factory.render(clip,false,1,0,0,-1,true,2);
    factory.render(clip,false,1,0,0,-1,true,2);
    check(std::all_of(clip.begin()+2400,clip.end(),[](auto v){return v==0;}),"Fade out on a frozen shot");
    factory.render(clip,false,1,0,0,-1,true,2);
    check(std::all_of(clip.begin(),clip.end(),[](auto v){return v==0;}),"Never loop a paused cue");
    factory.render(clip,false,1,0,0,-1,true,3);
    factory.render(clip,false,1,0,0,-1,true,4);
    checkTheme("assets/werk_null.wav",clip,4,.76f);
    const auto previous=clip[clip.size()-2];
    factory.render(clip,false,1,0,0,-1,true); // Skip before the quiet ending.
    check(std::abs(clip[0]-previous)<1000,"Skip continues the dark theme");
    checkTheme("assets/werk_null.wav",clip,5,.76f);
    factory.render(clip,false,1,0,0,-1,true);
    checkTheme("assets/werk_null.wav",clip,6,.76f);
    MusicMix partial;
    const auto incomplete=[](const std::string& path) {
        if (path=="assets/dorfklaenge.wav" || path=="assets/glutwacht.wav" ||
            path=="assets/erwachen.wav") return std::string{};
        if (path=="assets/morgentau.wav") return getAssetPath("assets/hainluft.wav"); // Too short.
        return getAssetPath(path);
    };
    check(!partial.load(0,incomplete) && partial.playable(),"Report damaged assets but keep usable music");
    for (int second=0;second<=4;++second) {
        partial.render(clip,second>=2,1,1,cue(Sound::Hit));
        if (second==1) checkTheme(pairs[1][0],clip,second,.64f);
        if (second==4) checkTheme(pairs[1][1],clip,second,.89f);
    }
    partial.render(clip,false,1,0,0,-1,true,0);
    partial.render(clip,false,1,0,0,-1,true,1);
    checkTheme("assets/werk_null.wav",clip,1,.76f);
    check(!partial.load(0,[](const std::string& path){
        return path=="assets/werk_null.wav" ? std::string{} : getAssetPath(path);
    }),"Report a missing factory theme");
    partial.render(clip,false,1);
    partial.render(clip,false,1,0,0,-1,true,0);
    partial.render(clip,false,1,0,0,-1,true,1);
    checkTheme("assets/erwachen.wav",clip,1,.76f,15*MusicMix::rate);
    check(!partial.load(0,[](const std::string&){return std::string{};}) && !partial.playable(),
          "A completely missing package leaves no stale audio");
}

static void checkVillagePlaylist() {
    // Identify each theme by its actual stereo samples just after the opening bar.
    constexpr int count=MusicMix::villageSongs;
    std::array<std::vector<Sint16>,count> themes;
    std::vector<Sint16> clip(2*MusicMix::rate);
    for (int i=0;i<count;++i) {
        MusicMix solo;
        check(solo.load(i),"Load village theme");
        for (int s=0;s<3;++s) solo.render(clip,false,1);
        themes[i]=clip;
    }
    MusicMix radio;
    check(radio.load(27),"Start a shuffled village session");
    std::array<bool,count> heard{};
    int last=-1;
    for (int second=0;second<=2+62*(2*count-1);++second) {
        radio.render(clip,false,1);
        const int phase=second%62;
        if (phase<2 && second>=62) {
            check(std::any_of(clip.begin(),clip.end(),[](int v){return std::abs(v)>100;}) &&
                  std::all_of(clip.begin(),clip.end(),[](int v){return std::abs(v)<32767;}),
                  "Every one-bar overlap is audible without clipping");
        }
        if (phase!=2) continue;
        const int id=int(std::find(themes.begin(),themes.end(),clip)-themes.begin());
        if ((second/62)%count==0) heard.fill(false);
        check(id<count && !heard[id] && id!=last,"Play every theme once and never repeat at the boundary");
        heard[id]=true;
        last=id;
    }

    MusicMix siege;
    check(siege.load(4),"Load an extended village theme before a raid");
    for (int second=0;second<=68;++second) {
        siege.render(clip,second>=58 && second<63,1);
        if (second==64) checkTheme("assets/kesselfeuer.wav",clip,2,.89f);
    }
    checkTheme("assets/muehlrad.wav",clip,6,.64f);
    MusicMix limited;
    check(!limited.load(0,[](const std::string& path){
        return path=="assets/weidenpfad.wav" || path=="assets/sternfaehre.wav" ? getAssetPath(path) : std::string{};
    }) && limited.playable(),"Keep a partial installation playable");
    for (int second=0;second<=126;++second) {
        limited.render(clip,false,1);
        if (second%62==2) check(clip==themes[second==64?5:3],"Skip missing music without duplicating fallback tracks");
    }
}

int main(int argc,char** argv) {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
    check(SDL_Init(SDL_INIT_AUDIO),"Initialize headless audio");
    checkSoundtrack();
    checkVillagePlaylist();
    GameSettings settings;
    settings.volume={50,40,0};
    check(settings.musicVolume()==.2f && settings.effectsVolume()==0,"Master and music multiply independently of effects");
    settings.volume[2]=80;
    check(settings.effectsVolume()==.4f,"Effects depend only on master and effects sliders");
    settings.volume[0]=0;
    check(settings.musicVolume()==0 && settings.effectsVolume()==0,"Master mute");
    settings.volume={100,0,100};
    check(settings.musicVolume()==0,"Music mute");
    {
        GameMusic device;
        check(device.start(settings),"Open a real SDL playback stream on the dummy driver");
        settings.volume[1]=100;
        device.update(true,settings,cue(Sound::Hit),.4f);
        SDL_Delay(80);
        check(device.outputs().size()>=2 && device.activeOutput()==0,"Start on the system default");
        const auto speaker=device.outputs()[1];
        check(device.selectOutput(1,settings) && device.activeOutput()==1 &&
              settings.audioDevice==speaker.name && !speaker.name.empty(),"Switch the running stream to the speaker");
        SDL_Delay(40);
        check(!device.selectOutput(-1,settings) && !device.selectOutput(int(device.outputs().size()),settings) &&
              device.activeOutput()==1 && settings.audioDevice==speaker.name,"Invalid selections keep the previous stream");
        settings.audioDevice="Disconnected speaker";
        check(device.refreshOutputs(settings) && device.activeOutput()==0 && settings.audioDevice=="Disconnected speaker",
              "Use the default temporarily without discarding the missing preference");
        settings.audioDevice=speaker.name;
        check(device.refreshOutputs(settings) && device.activeOutput()==1,"Restore the reconnected speaker");
        check(device.selectOutput(0,settings) && settings.audioDevice.empty() && device.activeOutput()==0,
              "Switch back to following the system");
    }

    {
        MusicMix village,battle,live;
        check(village.load() && battle.load() && live.load(),"All tracks, atmospheres and cues are packaged and aligned");
        constexpr int rate=MusicMix::rate;
        constexpr int samples=2*rate;
        std::vector<Sint16> quiet(17*samples),loud(quiet.size()),actual(quiet.size());
        village.render(quiet,false,1);
        battle.render(loud,true,1);
        const auto play=[&](int from,int to,bool combat) {
            live.render(std::span(actual).subspan(from,to-from),combat,1);
        };
        // Order just after a beat, release after combat. No scene restart at either end.
        play(0,4*samples+100,false);
        play(4*samples+100,10*samples,true);
        play(10*samples,17*samples,false);
        const auto matches=[&](const auto& reference,int begin,int end) {
            return std::equal(actual.begin()+begin,actual.begin()+end,reference.begin()+begin);
        };
        check(matches(quiet,0,4*samples+samples/4),"Wait until the next eighth note");
        check(!matches(quiet,5*samples,6*samples) && !matches(loud,5*samples,6*samples),
              "Crossfade instead of switching in a single sample");
        check(matches(loud,6*samples,13*samples) && !matches(quiet,6*samples,10*samples),
              "Battle plays in phase and holds through short pauses");
        check(matches(quiet,15*samples,17*samples),"Return to the same point in the village score");
        check(std::all_of(actual.begin(),actual.end(),[](int v){return std::abs(v)<32767;}),
              "No clipping across the transition");
        if (argc==2) {
            std::ofstream out(argv[1],std::ios::binary);
            out.write(reinterpret_cast<const char*>(actual.data()),actual.size()*sizeof(Sint16));
            check(out.good(),"Write the optional stereo listening sample");
        }

        std::vector<Sint16> part(samples);
        for (int second=17;second<=64;++second) {
            village.render(part,false,1);
            for (int offset=0;offset<samples;offset+=1024)
                live.render(std::span(actual).subspan(offset,std::min(1024,samples-offset)),
                            second==18 || second==23,1);
            if (second>=62) check(matches(part,0,samples),"Changing callback sizes preserves the shuffled overlap");
        }
        live.render(part,false,0);
        check(std::all_of(part.begin()+2400,part.end(),[](Sint16 v){return v==0;}),"Mute ramps to digital silence");
    }
    {
        MusicMix fx;
        check(fx.load(),"Load the effects bank");
        constexpr int samples=2*MusicMix::rate;
        std::vector<Sint16> first(samples),second(samples),third(samples);
        const auto silent=[](const auto& clip) {
            return std::all_of(clip.begin(),clip.end(),[](auto v){return v==0;});
        };
        fx.render(first,false,0,0,cue(Sound::Coin));
        fx.render(second,false,0,1);
        check(silent(first) && silent(second),"Silent events never replay on unmute");
        for (int i=0;i<int(Sound::Count);++i) {
            for (auto* clip:{&first,&second,&third}) {
                fx.render(*clip,false,0,1,cue(Sound(i)));
                check(!silent(*clip),"Every take is audible with music muted");
            }
            check(first!=second && first!=third && second!=third,"Three distinct takes per cue");
        }
        fx.render(first,false,0,1,cue(Sound::Stomp));
        fx.render(second,false,0,1,cue(Sound::Stomp));
        fx.render(third,false,0,1,cue(Sound::Stomp));
        fx.render(std::span(third).first(2400),false,0,1,cue(Sound::Stomp));
        fx.render(std::span(third).subspan(2400),false,0,1,cue(Sound::Stomp));
        check(first==third,"Suppress duplicate stomps without restarting the sample");
        fx.render(first,false,0,1,0,0);
        fx.render(second,false,0,1,0,1);
        check(!silent(first) && !silent(second) && first!=second,"Day and night sound different");
        fx.render(third,false,0,1);
        check(silent(std::span(third).last(samples/4)),"Fade out the village when leaving");
        fx.render(first,true,1,1,cue(Sound::Count)-1,.5f);
        check(std::all_of(first.begin(),first.end(),[](int v){return std::abs(v)<32767;}),
              "No clipping under simultaneous combat, ambience and village sounds");
        fx.render(second,false,0,0);
        check(silent(std::span(second).last(samples/2)),"Master mute includes atmosphere and action sounds");
    }
    SDL_Quit();
}
