#include "start_menu.h"
#include "engine/ui/display.h"
#include "game/audio/game_music.h"
#include "game/i18n/language.h"
#include "world_scene.h"
#include <future>
#include "engine/ui/text.h"
#include "engine/view/figure_animations.h"

namespace {
constexpr SDL_Color ivory{255,248,213,255},gold{255,206,100,255},ink{12,23,39,255};
struct Layout {
    float x,y,scale,pitch;
    Layout(int w,int h,bool expand=true) : x(w*.5f),y(h*.5f),scale(std::max(.1f,std::min(w/330.f,h/270.f))),
        pitch(expand ? std::clamp(h/270.f,scale,2*scale) : scale) {}
    SDL_FRect returnButton(bool leave) const { return box(leave?57.f:-57.f,165,106,28); }
    SDL_FRect box(float cx,float cy,float width,float height) const {
        // Keep the nine-slice button edges together at fractional display scales.
        return {std::round(x+(cx-width/2)*scale),std::round(y+(cy-135)*pitch-height*.5f*scale),
                std::round(width*scale),std::round(height*scale)};
    }
    // Let button rows use the extra vertical room in portrait orientation.
    // Icons, the title and slider grips keep their original aspect ratios.
    SDL_FRect control(float cx,float cy,float width,float height) const {
        return box(cx,cy,width,height*pitch/scale);
    }
};
// Six pixels of travel margin leave room for the grip at both ends.
SDL_FRect sliderTrack(SDL_FRect bounds) {
    const float scale=bounds.w/132;
    const float inset=std::round(6*scale),height=std::round(7*scale);
    return {bounds.x+inset,std::round(bounds.y+(bounds.h-height)/2),bounds.w-2*inset,height};
}

// The last ten pixels of the rate track form a separate stop for MAX.
constexpr float rateEnd=110.f/120;
constexpr int rateSpan=GameSettings::maxFps-GameSettings::minFps;
float ratePosition(int fps) {
    return fps ? (fps-GameSettings::minFps)*rateEnd/rateSpan : 1.f;
}

int rateAt(float position) {
    if (position>=(1+rateEnd)*.5f) return 0;
    return GameSettings::minFps+int(std::round(rateSpan*std::min(position/rateEnd,1.f)));
}

constexpr const char* qualityNames[]={"SPARSAM","BALANCIERT","HOCH"};
constexpr const char* sliderNames[]={"BILDRATE","GESAMT","MUSIK","EFFEKTE"};
constexpr const char* direction[]={"OBEN","LINKS","UNTEN","RECHTS"};
constexpr const char* commands[]={"BAUEN","KASERNE","DORF","HANDEL","KARTE"};
static_assert(std::size(commands)==GameSettings::ShortcutCount);

std::string outputLabel(const GameMusic::Output& output,bool compact=false) {
    auto label=SoloWorld::display(output.name);
    if (label.empty()) {
        // A missing glyph in a device name must not hide the rest of the name.
        for (unsigned char c:output.name) {
            if (c>=32 && c<127) label+=char(c);
            else if ((c&0xc0)!=0x80) label+='?';
        }
    }
    // Keep the useful part of long driver names on the buttons. The heading
    // has room for the full device description once it is selected.
    const auto suffix=label.rfind(" (");
    if (compact && label.size()>42 && suffix>=12 && suffix<=42 && label.back()==')')
        label.resize(suffix);
    const size_t limit=compact ? 42 : 60;
    if (label.size()>limit) label=label.substr(0,limit-15)+"..."+label.substr(label.size()-12);
    if (output.occurrence) label+=" ("+std::to_string(output.occurrence+1)+")";
    return label;
}
}

struct StartMenu::Loading {
    explicit Loading(SDL_Renderer* renderer,bool boot)
        : art(FigureAnimations::load(renderer,boot ? "assets/boot_dynamo.png" : "assets/journey.png"),SDL_DestroyTexture) {}
    Texture art;
    double elapsed=0;
    bool painted=false,creating=false,cancel=false,openAudio=false;
    // Futures are joined before destroying the session they read.
    std::unique_ptr<SceneManager> session;
    std::unique_ptr<WorldScene> scene;
    std::future<std::unique_ptr<WorldPreparation>> world;
    std::future<std::unique_ptr<Sunrise>> panorama;
};

StartMenu::StartMenu(SDL_Renderer* r,SceneManager& sm,GameMusic* player)
    : renderer(r),owner(sm),audio(player),art(FigureAnimations::load(r,"assets/menu.png"),SDL_DestroyTexture),
      logo(FigureAnimations::load(r,"assets/das_kraftwerk.png"),SDL_DestroyTexture),
      crest(FigureAnimations::load(r,"assets/morgenhain_crest.png"),SDL_DestroyTexture),
      worldArt(FigureAnimations::load(r,"assets/world_icons.png"),SDL_DestroyTexture),
      rateArt(FigureAnimations::load(r,"assets/fps_slider.png"),SDL_DestroyTexture),
      volumeArt(FigureAnimations::load(r,"assets/volume_slider.png"),SDL_DestroyTexture),
      speaker(FigureAnimations::load(r,"assets/audio_output.png"),SDL_DestroyTexture),
      returnArt(FigureAnimations::load(r,"assets/return_menu.png"),SDL_DestroyTexture) {
    i18n::select(owner.settings.language);
    pending=std::make_unique<Loading>(r,true);
    pending->openAudio=audio && audio->outputs().empty();
    pending->panorama=std::async(std::launch::async,[sound=pending->openAudio ? audio : nullptr] {
        if (sound) sound->prepare();
        return std::make_unique<Sunrise>(nullptr);
    });
}

StartMenu::~StartMenu() {
    if (page==Direct || page==WorldForm || valueInput) {
        if (auto* window=SDL_GetRenderWindow(renderer)) SDL_StopTextInput(window);
    }
}

bool StartMenu::handlesEscape() const { return pending || page!=Home || game!=nullptr; }

int StartMenu::outputCount() const {
    return audio ? int(audio->outputs().size()) : 0;
}

void StartMenu::refreshOutputs() {
    if (audio) audio->refreshOutputs(owner.settings);
    if (page!=Outputs) return;
    const int active=audio ? std::max(0,audio->activeOutput()) : 0;
    firstOutput=active/outputsPerPage*outputsPerPage;
    focus=active-firstOutput;
    status.clear();
}

void StartMenu::change(Page next) {
    if (auto* window=SDL_GetRenderWindow(renderer)) {
        if (next==Direct) SDL_StartTextInput(window);
        else if (page==Direct || page==WorldForm) SDL_StopTextInput(window);
    }
    buttons={};
    valueTap.reset();
    page=next;
    slider.reset();
    status.clear();
    binding=-1;
    focus=0;
    if (page==Outputs) refreshOutputs();
    if (page==WorldForm) selectInput(0);
}

void StartMenu::leave() {
    returnChoice=ReturnChoice::Closed;
    const bool online=bool(lan);
    game.reset();
    lan.reset();
    if (online) return change(Multiplayer);
    if (page==Outputs) return change(Settings);
    if (page==WorldDeletion) return change(WorldForm);
    if (page==WorldForm) return change(Worlds);
    if (page==Settings && !owner.villageDirectory.empty() && !owner.settings.save(owner.villageDirectory)) {
        change(Home);
        status=i18n::tr("EINSTELLUNGEN KONNTEN NICHT GESPEICHERT WERDEN");
        return;
    }
    change(page==Direct ? Multiplayer : Home);
}

void StartMenu::start(const std::filesystem::path& profile,unsigned seed,
                      SceneManager::Chronicle mode,std::string title,bool creating) {
    auto session=std::make_unique<SceneManager>();
    session->worldSeed=seed;
    session->menuEnabled=true;
    session->settings=owner.settings;
    session->villageDirectory=owner.villageDirectory;
    if (!profile.empty() && !session->villageDirectory.empty()) {
        session->villageDirectory/=profile;
        std::error_code error;
        std::filesystem::create_directories(session->villageDirectory,error);
        if (error) {
            leave();
            status=i18n::tr("SPEICHERORT NICHT VERFUEGBAR");
            return;
        }
    }
    session->chronicle=mode;
    session->worldName=std::move(title);
    pending=std::make_unique<Loading>(renderer,false);
    pending->creating=creating;
    pending->session=std::move(session);
    pending->world=std::async(std::launch::async,[source=pending->session.get()] {
        return std::make_unique<WorldPreparation>(*source);
    });
}

void StartMenu::advanceLoading(double dt) {
    auto& p=*pending;
    p.elapsed+=std::max(0.,dt);
    if (!p.painted) return;
    constexpr auto poll=std::chrono::seconds(0);
    try {
        if (p.session) {
            if (!p.scene && p.world.wait_for(poll)!=std::future_status::ready) return;
            if (p.cancel) {
                pending.reset();
                return leave();
            }
            if (!p.scene) {
                p.scene=std::make_unique<WorldScene>(renderer,*p.session,p.world.get());
                return;
            }
            if (!p.scene->prepareOpening()) return;
            p.session->setScene(std::move(p.scene));
            game=std::move(p.session);
        } else {
            if (p.panorama.wait_for(poll)!=std::future_status::ready) return;
            landscape=p.panorama.get();
            landscape->attach(renderer);
            if (p.openAudio && !audio->start(owner.settings))
                SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO,"Audio unavailable: %s",SDL_GetError());
        }
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"Load failed: %s",error.what());
        leave();
        status=i18n::tr("WELT KONNTE NICHT GELADEN WERDEN");
    }
    pending.reset();
}

void StartMenu::drawLoading(int w,int h) {
    auto& p=*pending;
    const bool boot=!p.session;
    SDL_SetRenderDrawColor(renderer,16,28,52,255);
    SDL_RenderClear(renderer);
    const float scale=std::max(.5f,std::floor(std::min(w/200.f,h/132.f)));
    const float x=std::floor(w*.5f),y=std::floor(h*.5f);
    if (p.art) {
        const int frame=boot ? int(std::fmod(p.elapsed,1.44)/.06)%24 : int(std::fmod(p.elapsed,1.12)/.07)%16;
        const SDL_FRect src{float(frame%4*112),float(frame/4*58),112,58};
        const SDL_FRect dst{x-56*scale,y-40*scale,112*scale,58*scale};
        SDL_RenderTexture(renderer,p.art.get(),&src,&dst);
    }
    const auto label=[&](const std::string& value,float offset,SDL_Color color) {
        Text text(std::max(1,int(scale)),color,1,renderer);
        text.drawText(std::round(x-text.measureTextWidth(value)*.5f),y+offset*scale,value,false);
    };
    label(boot ? i18n::tr("KRAFTWERK STARTET") :
          p.creating ? i18n::tr("WELT ENTSTEHT") : i18n::tr("WELT WIRD GELADEN"),23,gold);
    if (!boot && !p.session->worldName.empty()) label(p.session->worldName,36,ivory);
    p.painted=true;
}

std::vector<StartMenu::Item> StartMenu::items() const {
    int w,h;
    Display::size(renderer,&w,&h);
    Layout layout(w,h);
    std::vector<Item> entries;
    const auto add=[&](Action action,float y,const std::string& value,float x=0,float width=160,float height=22) {
        entries.push_back({action,layout.control(x,y,width,height),value});
    };
    if (page==Home) {
        add(Solo,115,i18n::tr("EINZELSPIELER"),0,160,24);
        add(Multi,144,i18n::tr("MEHRSPIELER"),0,160,24);
        add(Story,173,i18n::tr("STORYMODUS"),0,160,24);
        add(Options,209,i18n::tr("EINSTELLUNGEN"),0,160,24);
    } else if (page==Worlds) {
        for (int i=firstWorld;i<std::min(int(worlds.size()),firstWorld+pageSize);++i) {
            const float y=61+32.f*(i-firstWorld);
            add(OpenWorld,y,worlds[i].name,-57,144,28);
            entries.back().world=i;
            add(CopySeed,y,std::to_string(worlds[i].seed),57,80,28);
            entries.back().world=i;
            add(EditWorld,y,"",115,28,28);
            entries.back().world=i;
        }
        if (firstWorld) add(Previous,188,"<",-69,46,19);
        if (firstWorld+pageSize<int(worlds.size())) add(Next,188,">",69,46,19);
        add(NewWorld,233,i18n::tr("NEUE WELT"),-54,146,25);
        add(Back,233,i18n::tr("ZURUECK"),77,100,25);
    } else if (page==WorldForm) {
        add(WorldName,73,SoloWorld::display(name),0,234,26);
        if (editing<0) {
            add(Seed,124,seedText,-54,126,26);
            add(Roll,124,"",29,32,26);
            add(Paste,124,i18n::tr("EINFUEGEN"),83,68,26);
        }
        add(Confirm,191,editing<0?i18n::tr("ERSTELLEN UND SPIELEN"):i18n::tr("SPEICHERN"),0,234,26);
        add(Back,230,i18n::tr("ABBRECHEN"),editing<0?0.f:-59.f,116);
        if (editing>=0) add(DeleteWorld,230,i18n::tr("WELT LOESCHEN"),61,112);
    } else if (page==WorldDeletion) {
        add(Back,191,i18n::tr("ABBRECHEN"),-61,112,26);
        add(ConfirmDelete,191,i18n::tr("LOESCHEN"),61,112,26);
    } else if (page==Multiplayer) {
        add(Demo1,68,i18n::tr("MIRAS BLUETENTAL"),0,196);
        add(Demo2,92,i18n::tr("FINNS FELSENHAIN"),0,196);
        add(Demo3,116,i18n::tr("NOAS FLUSSAUE"),0,196);
        add(Host,162,i18n::tr("WELT OEFFNEN"),0,196);
        add(Join,186,i18n::tr("DIREKT BEITRETEN"),0,196);
        add(Back,231,i18n::tr("ZURUECK"),0,116);
    } else if (page==Direct) {
        add(Address,109,address.empty()?"IP:PORT":address,0,208,26);
        add(Connect,148,i18n::tr("BEITRETEN"));
        add(Back,219,i18n::tr("ZURUECK"),0,116);
    } else if (page==Lobby) {
        if (lan->state()==LanSession::Request) add(Accept,158,i18n::tr("GAST ZULASSEN"));
        add(Back,218,i18n::tr("ABBRECHEN"),0,116);
    } else if (page==Outputs) {
        for (int i=firstOutput;i<std::min(firstOutput+outputsPerPage,outputCount());++i) {
            add(Output,61+24.f*(i-firstOutput),i ? outputLabel(audio->outputs()[i],true) :
                i18n::tr("SYSTEMSTANDARD"),0,252,22);
        }
        if (outputCount()>outputsPerPage) {
            add(PrevOutputs,183,"<",-58,50,20);
            add(NextOutputs,183,">",58,50,20);
        }
        add(TestOutput,233,i18n::tr("TON TESTEN"),-64,118);
        add(Back,233,i18n::tr("ZURUECK"),64,118);
    } else {
        const auto& s=owner.settings;
        add(Graphics,41,i18n::tr(qualityNames[s.quality]),-38,68,21);
        add(Language,41,i18n::nativeName(s.language),89,68,21);
        for (int i=0;i<=Effects-Rate;++i) {
            const float y=64+20.f*i;
            const auto value=i ? std::to_string(s.volume[i-1])+" %" :
                               s.fps ? std::to_string(s.fps)+" FPS" : i18n::tr("MAX");
            add(Action(Rate+i),y,value,-5,132,20);
            entries.back().valueBox=layout.control(94,y,58,18);
        }
        const auto keyLabel=[&](int i, SDL_Scancode key) {
            return binding==i ? "..." : GameSettings::keyName(key);
        };
        for (int i=0;i<4;++i)
            add(Action(Up+i),155,keyLabel(i,s.camera[i]),(i-1.5f)*63,58,20);
        for (int i=0;i<GameSettings::ShortcutCount;++i)
            add(Action(Build+i),190,keyLabel(4+i,s.shortcuts[i]),(i-2.f)*50,46,20);
        add(Reset,233,i18n::tr("STANDARD"),-89,74);
        add(AudioMenu,233,i18n::tr("TONAUSGABE"),0,96);
        add(Back,233,i18n::tr("FERTIG"),89,74);
    }
    return entries;
}

void StartMenu::activate(Action action,int step) {
    if (action!=TestOutput) playSound(Sound::Click);
    auto& settings=owner.settings;
    status.clear();
    switch (action) {
    case Solo: case OpenWorld: case NewWorld: case EditWorld: case CopySeed:
    case DeleteWorld: case ConfirmDelete:
    case Next: case Previous: case WorldName: case Seed: case Roll: case Paste: case Confirm:
        return worldAction(action);
    case Story: start("worlds/story",storySeed,SceneManager::Following); break;
    case Demo1: start("worlds/demo-mira",86231); break;
    case Demo2: start("worlds/demo-finn",45325); break;
    case Demo3: start("worlds/demo-noa",91912); break;
    case Multi: change(Multiplayer); break;
    case Options: change(Settings); break;
    case Reset:
        settings={};
        i18n::select(settings.language);
        binding=-1;
        refreshOutputs();
        break;
    case AudioMenu: change(Outputs); break;
    case PrevOutputs: case NextOutputs: {
        const int pages=(outputCount()+outputsPerPage-1)/outputsPerPage;
        firstOutput=(firstOutput/outputsPerPage+pages+(action==NextOutputs?1:-1))%pages*outputsPerPage;
        focus=0;
        break;
    }
    case Output:
        if (!audio->selectOutput(firstOutput+focus,settings)) status=i18n::tr("AUSGABE NICHT VERFUEGBAR");
        else if (!owner.villageDirectory.empty() && !settings.save(owner.villageDirectory))
            status=i18n::tr("EINSTELLUNGEN KONNTEN NICHT GESPEICHERT WERDEN");
        break;
    case TestOutput:
        if (!audio || audio->activeOutput()<0) refreshOutputs();
        if (!audio || audio->activeOutput()<0) status=i18n::tr("KEIN AUDIOGERAET");
        else if (!settings.volume[0]) status=i18n::tr("GESAMTLAUTSTAERKE IST STUMM");
        else if (!settings.volume[2]) status=i18n::tr("EFFEKTE SIND STUMM");
        else playSound(Sound::Upgrade);
        break;
    case Language:
        settings.language=i18n::cycle(settings.language,step);
        i18n::select(settings.language);
        break;
    case Back: leave(); break;
    case Join: change(Direct); break;
    case Address:
        if (auto* window=SDL_GetRenderWindow(renderer)) SDL_StartTextInput(window);
        break;
    case Host: case Connect:
        lan=std::make_unique<LanSession>();
        if (action==Host ? lan->host() : lan->join(address)) change(Lobby);
        else {
            lan.reset();
            status=action==Host?i18n::tr("PORT 37241 BELEGT"):i18n::tr("LAN ADRESSE PRUEFEN");
        }
        break;
    case Accept:
        lan->approve();
        start("worlds/coop",owner.worldSeed);
        break;
    case Graphics: settings.quality=GameSettings::Quality((settings.quality+3+step)%3); break;
    case Rate: {
        constexpr int unlimited=GameSettings::maxFps+1;
        const int current=settings.fps ? settings.fps : unlimited;
        const int next=std::clamp(current+step,GameSettings::minFps,unlimited);
        settings.fps=next==unlimited ? 0 : next;
        break;
    }
    case Master: case Music: case Effects: {
        int& level=settings.volume[action-Master];
        level=std::clamp(level+step,0,100);
        break;
    }
    default: binding=action-Up; break;
    }
}

void StartMenu::beginValue(const Item& item) {
    valueTap.reset();
    const auto& s=owner.settings;
    const auto text=item.action==Rate ? (s.fps ? std::to_string(s.fps) : "") :
                                        std::to_string(s.volume[item.action-Master]);
    valueInput=ValueInput{item.action,text};
    replaceInput=true;
    status.clear();
    if (auto* window=SDL_GetRenderWindow(renderer)) {
        const auto box=item.valueBox;
        const SDL_Rect area{int(box.x),int(box.y),int(box.w),int(box.h)};
        SDL_SetTextInputArea(window,&area,0);
        const auto props=SDL_CreateProperties();
        SDL_SetNumberProperty(props,SDL_PROP_TEXTINPUT_TYPE_NUMBER,SDL_TEXTINPUT_TYPE_NUMBER);
        SDL_StartTextInputWithProperties(window,props);
        SDL_DestroyProperties(props);
    }
}

void StartMenu::typeValue(const char* digits) {
    if (!digits || !*digits) return;
    std::string value=replaceInput ? "" : valueInput->text;
    for (;*digits;++digits) {
        if (*digits<'0' || *digits>'9' || value.size()==3) {
            valueInput->text.clear();
            status=valueInput->action==Rate ? i18n::tr("ZAHL VON 30 BIS 500 EINGEBEN") :
                                             i18n::tr("ZAHL VON 0 BIS 100 EINGEBEN");
            return;
        }
        value+=*digits;
    }
    valueInput->text=value;
    replaceInput=false;
    status.clear();
}

void StartMenu::finishValue(ValueExit how) {
    if (how!=ValueExit::Cancel) {
        const bool rate=valueInput->action==Rate;
        const int value=SDL_atoi(valueInput->text.c_str());
        const int min=rate ? GameSettings::minFps : 0;
        const int max=rate ? GameSettings::maxFps : 100;
        if (!valueInput->text.empty() && value>=min && value<=max) {
            if (rate) owner.settings.fps=value;
            else owner.settings.volume[valueInput->action-Master]=value;
        } else if (how==ValueExit::Confirm) {
            status=rate ? i18n::tr("ZAHL VON 30 BIS 500 EINGEBEN") : i18n::tr("ZAHL VON 0 BIS 100 EINGEBEN");
            replaceInput=true;
            return;
        }
    }
    valueInput.reset();
    replaceInput=false;
    status.clear();
    if (auto* window=SDL_GetRenderWindow(renderer)) SDL_StopTextInput(window);
}

void StartMenu::handleReturnPrompt(const SDL_Event& event,int w,int h) {
    const auto choose=[&](ReturnChoice choice) {
        playSound(Sound::Click);
        buttons={};
        returnChoice=ReturnChoice::Closed;
        if (choice==ReturnChoice::Leave) leave();
    };
    if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        buttons={};
        switch (event.key.scancode) {
        case SDL_SCANCODE_ESCAPE: return choose(ReturnChoice::Resume);
        case SDL_SCANCODE_LEFT: returnChoice=ReturnChoice::Resume; break;
        case SDL_SCANCODE_RIGHT: returnChoice=ReturnChoice::Leave; break;
        case SDL_SCANCODE_TAB:
            returnChoice=returnChoice==ReturnChoice::Resume ? ReturnChoice::Leave : ReturnChoice::Resume;
            break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE:
            return choose(returnChoice);
        default: break;
        }
        return;
    }
    // Both ends of the same gesture must land on the same button.
    const auto down=buttons.down;
    const bool mouse=event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.which!=SDL_TOUCH_MOUSEID &&
                     event.button.button==SDL_BUTTON_LEFT && !buttons.finger;
    const bool tap=event.type==SDL_EVENT_FINGER_UP && buttons.finger==event.tfinger.fingerID;
    buttons.update(event,w,h);
    if (!down || (!mouse && !tap)) return;
    const auto up=tap ? SDL_FPoint{event.tfinger.x*w,event.tfinger.y*h} : buttons.point;
    for (auto choice:{ReturnChoice::Resume,ReturnChoice::Leave}) {
        const auto box=Layout(w,h,false).returnButton(choice==ReturnChoice::Leave);
        if (SDL_PointInRectFloat(&*down,&box) && SDL_PointInRectFloat(&up,&box)) return choose(choice);
    }
}

void StartMenu::handleEvent(SDL_Event& event) {
    if (pending) {
        if (pending->session && event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_ESCAPE)
            pending->cancel=true;
        return;
    }
    if ((event.type==SDL_EVENT_AUDIO_DEVICE_ADDED || event.type==SDL_EVENT_AUDIO_DEVICE_REMOVED) &&
        !event.adevice.recording) return refreshOutputs();
    const bool key=event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat;
    const auto code=key ? event.key.scancode : SDL_SCANCODE_UNKNOWN;
    const bool escape=code==SDL_SCANCODE_ESCAPE;
    if (event.type==SDL_EVENT_KEY_DOWN && event.key.repeat && event.key.scancode==SDL_SCANCODE_ESCAPE) return;
    int w,h;
    Display::size(renderer,&w,&h);
    if (returnChoice!=ReturnChoice::Closed) return handleReturnPrompt(event,w,h);
    if (game) {
        if (escape && !game->handlesEscape()) {
            if (!game->returnToPreviousAfterEvent()) {
                buttons={};
                returnChoice=ReturnChoice::Resume;
                return;
            }
            SDL_Event back{};
            game->handleEvent(back);
        } else game->handleEvent(event);
        if (game->menuRequested) leave();
        return;
    }
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_FINGER_CANCELED) valueTap.reset();
    if (valueInput) {
        if (escape || event.type==SDL_EVENT_WINDOW_FOCUS_LOST) return finishValue(ValueExit::Cancel);
        if (event.type==SDL_EVENT_TEXT_INPUT) return typeValue(event.text.text);
        if (event.type==SDL_EVENT_KEY_DOWN) {
            const bool ctrl=(event.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI))!=0;
            if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER || code==SDL_SCANCODE_TAB)
                return finishValue(ValueExit::Confirm);
            if (ctrl && code==SDL_SCANCODE_A) replaceInput=true;
            if (ctrl && code==SDL_SCANCODE_V) {
                char* paste=SDL_GetClipboardText();
                typeValue(paste);
                SDL_free(paste);
            }
            if (event.key.scancode==SDL_SCANCODE_BACKSPACE || event.key.scancode==SDL_SCANCODE_DELETE) {
                if (replaceInput) valueInput->text.clear();
                else if (!valueInput->text.empty()) valueInput->text.pop_back();
                replaceInput=false;
                status.clear();
            }
            return;
        }
    }
    if (escape) {
        if (binding!=-1) { binding=-1; status.clear(); return; }
        return leave();
    }
    if (lan && lan->state()==LanSession::Playing) return lan->control(event,w,h,owner.settings);
    const auto pressed=buttons.down;
    const auto finger=buttons.finger;
    buttons.update(event,w,h);
    if (key) buttons={};
    if (binding!=-1 && key) {
        if (owner.settings.bind(binding,code)) { status.clear(); binding=-1; }
        else status=i18n::tr("NUR A BIS Z ODER 0 BIS 9   ESC BRICHT AB");
        return;
    }
    if (page==Outputs && event.type==SDL_EVENT_MOUSE_WHEEL && outputCount()>outputsPerPage) {
        if (event.wheel.y) activate(event.wheel.y>0 ? PrevOutputs : NextOutputs);
        return;
    }
    if (page==Worlds && event.type==SDL_EVENT_MOUSE_WHEEL) {
        if (event.wheel.y>0 && firstWorld) activate(Previous);
        if (event.wheel.y<0 && firstWorld+pageSize<int(worlds.size())) activate(Next);
        return;
    }
    if (page==WorldForm && (focus==0 || (focus==1 && editing<0))) {
        if (event.type==SDL_EVENT_TEXT_INPUT) return input(event.text.text);
        if (event.type==SDL_EVENT_KEY_DOWN) {
            const bool ctrl=(event.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI))!=0;
            auto& field=focus ? seedText : name;
            if (ctrl && code==SDL_SCANCODE_A) { replaceInput=true; return; }
            if (ctrl && code==SDL_SCANCODE_C && focus) return copySeed(seedText);
            if (ctrl && code==SDL_SCANCODE_V) {
                if (focus) return pasteSeed();
                char* paste=SDL_GetClipboardText();
                input(paste);
                SDL_free(paste);
                return;
            }
            if (event.key.scancode==SDL_SCANCODE_BACKSPACE || event.key.scancode==SDL_SCANCODE_DELETE) {
                if (replaceInput) field.clear();
                else if (!field.empty()) {
                    if (static_cast<unsigned char>(field.back())>=128) field.pop_back();
                    field.pop_back();
                }
                replaceInput=false;
                status.clear();
                return;
            }
            if (code==SDL_SCANCODE_SPACE) return;
            if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER) {
                if (!focus && editing<0) return selectInput(1);
                return activate(Confirm);
            }
        }
    }
    if (page==Direct) {
        auto insert=[&](const char* s) {
            if (!s) return;
            for (;*s && address.size()<21;++s)
                if ((*s>='0' && *s<='9') || *s=='.' || *s==':') address+=*s;
            status.clear();
        };
        if (event.type==SDL_EVENT_TEXT_INPUT) return insert(event.text.text);
        if (code==SDL_SCANCODE_V && (event.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI))) {
            char* paste=SDL_GetClipboardText();
            insert(paste);
            SDL_free(paste);
            return;
        }
        if (event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_BACKSPACE && !address.empty())
            address.pop_back();
    }
    const auto entries=items();
    const int count=static_cast<int>(entries.size());
    if (slider) {
        if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST ||
            (event.type==SDL_EVENT_FINGER_CANCELED && slider->touch && event.tfinger.fingerID==slider->finger))
            slider.reset();
        if (event.type==SDL_EVENT_KEY_DOWN) return;
    }
    if (event.type==SDL_EVENT_KEY_DOWN && entries[focus].isSlider()) {
        const auto focused=entries[focus].action;
        const int range=focused==Rate ? GameSettings::maxFps : 100;
        switch (event.key.scancode) {
        case SDL_SCANCODE_LEFT: return activate(focused,-1);
        case SDL_SCANCODE_RIGHT: return activate(focused,1);
        case SDL_SCANCODE_HOME: return activate(focused,-range);
        case SDL_SCANCODE_END: return activate(focused,range);
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE:
            if (key) beginValue(entries[focus]);
            return;
        default: break;
        }
    }
    if (key) {
        if (page==WorldForm && (code==SDL_SCANCODE_DOWN || code==SDL_SCANCODE_TAB ||
            code==SDL_SCANCODE_UP || code==SDL_SCANCODE_LEFT || code==SDL_SCANCODE_RIGHT)) {
            const bool back=code==SDL_SCANCODE_UP || code==SDL_SCANCODE_LEFT ||
                            (code==SDL_SCANCODE_TAB && (event.key.mod&SDL_KMOD_SHIFT));
            return selectInput((focus+(back?-1:1)+count)%count);
        }
        if (code==SDL_SCANCODE_DOWN || code==SDL_SCANCODE_TAB) focus=(focus+1)%count;
        if (code==SDL_SCANCODE_UP) focus=(focus+count-1)%count;
        const auto action=entries[focus].action;
        if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER || code==SDL_SCANCODE_SPACE)
            activate(action==Address ? Connect : action);
        if (code==SDL_SCANCODE_RIGHT || code==SDL_SCANCODE_LEFT) {
            const int step=code==SDL_SCANCODE_LEFT?-1:1;
            if (page==Outputs && outputCount()>outputsPerPage) activate(step>0 ? NextOutputs : PrevOutputs);
            else if (action==Graphics || action==Language) activate(action,step);
            else focus=(focus+step+count)%count;
        }
        return;
    }
    const bool touch=event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_MOTION ||
                     event.type==SDL_EVENT_FINGER_UP;
    const bool down=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_FINGER_DOWN;
    const bool up=event.type==SDL_EVENT_MOUSE_BUTTON_UP || event.type==SDL_EVENT_FINGER_UP;
    SDL_FPoint point;
    if (touch) point={event.tfinger.x*w,event.tfinger.y*h};
    else if (event.type==SDL_EVENT_MOUSE_MOTION && event.motion.which!=SDL_TOUCH_MOUSEID)
        point={event.motion.x,event.motion.y};
    else if ((up || down) && event.button.which!=SDL_TOUCH_MOUSEID &&
             (event.button.button==SDL_BUTTON_LEFT || event.button.button==SDL_BUTTON_RIGHT))
        point={event.button.x,event.button.y};
    else return;

    // Keep the initiating pointer on its channel, even outside the track.
    // Releasing over another control must not activate it.
    const auto adjust=[&](const Item& item) {
        const bool rate=item.action==Rate;
        const auto track=sliderTrack(item.bounds);
        const float fraction=std::clamp((point.x-track.x)/track.w,0.f,1.f);
        if (rate) owner.settings.fps=rateAt(fraction);
        else owner.settings.volume[item.action-Master]=int(std::round(100*fraction));
    };
    if (slider) {
        if (touch!=slider->touch || (touch && event.tfinger.fingerID!=slider->finger) ||
            (!touch && (down || up) && event.button.button!=SDL_BUTTON_LEFT)) return;
        adjust(entries[slider->index]);
        if (up) {
            playSound(Sound::Click);
            slider.reset();
        }
        return;
    }
    if (valueInput) {
        if (!down || SDL_PointInRectFloat(&point,&entries[focus].valueBox)) return;
        finishValue(ValueExit::Blur);
    }
    if ((touch || page==WorldForm || page==WorldDeletion) && !down && !up) return;
    const auto lastTap=valueTap;
    if (down) valueTap.reset();
    for (int i=0;i<count;++i) {
        const auto& item=entries[i];
        if (item.isSlider() && SDL_PointInRectFloat(&point,&item.valueBox)) {
            focus=i;
            if (down && (touch || event.button.button==SDL_BUTTON_LEFT)) {
                binding=-1;
                status.clear();
                const auto now=SDL_GetTicks();
                const bool twice=touch ? lastTap && lastTap->action==item.action && now-lastTap->time<=400 :
                                         event.button.clicks==2;
                if (twice) beginValue(item);
                else if (touch) valueTap=Tap{item.action,now};
            }
            return;
        }
        if (!SDL_PointInRectFloat(&point,&item.bounds)) continue;
        if (page==WorldDeletion && up && (!pressed || !SDL_PointInRectFloat(&*pressed,&item.bounds) ||
            (touch ? finger!=event.tfinger.fingerID : finger || event.button.button!=SDL_BUTTON_LEFT))) return;
        if (down) {
            if (!item.isSlider() || (!touch && event.button.button!=SDL_BUTTON_LEFT)) return;
            slider=Drag{i,touch,touch ? event.tfinger.fingerID : 0};
            focus=i;
            binding=-1;
            status.clear();
            return adjust(item);
        }
        focus=i;
        if (up && !item.isSlider()) {
            binding=-1;
            const auto action=item.action;
            if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_RIGHT) {
                if (action==Graphics || action==Language) activate(action,-1);
            } else activate(action);
        }
        return;
    }
}

void StartMenu::update(double dt) {
    if (pending) {
        if (lan) {
            int w,h;
            Display::size(renderer,&w,&h);
            lan->poll(nullptr,w,h);
            if (lan->state()==LanSession::Failed) pending->cancel=true;
        }
        return advanceLoading(dt);
    }
    if (!game) clock+=dt;
    if (lan) {
        int w,h;
        Display::size(renderer,&w,&h);
        const auto before=lan->state();
        lan->poll(game.get(),w,h);
        if (lan->state()==LanSession::Failed) {
            leave();
            status=before==LanSession::Playing?i18n::tr("VERBINDUNG BEENDET"):i18n::tr("VERBINDUNG FEHLGESCHLAGEN");
        } else if (lan->state()!=before) focus=0;
    }
    if (game) {
        if (game->menuRequested) return leave();
        if (returnChoice!=ReturnChoice::Closed && !lan) return;
        game->update(dt);
        const auto actions=game->takeSounds();
        sounds|=actions;
        if (lan) lan->queueSounds(actions);
    } else if (lan) sounds|=lan->takeSounds();
}

void StartMenu::backdrop(int w,int h) {
    SDL_SetRenderDrawColor(renderer,12,23,39,255);
    SDL_RenderClear(renderer);
    if (landscape) landscape->render(renderer,w,h,clock,owner.settings.quality);
    if (page!=Home) dimBackground();
}

void StartMenu::dimBackground() {
    const SDL_FRect shade{34,74,2,2};
    SDL_SetTextureAlphaMod(art.get(),161);
    SDL_RenderTexture(renderer,art.get(),&shade,nullptr);
    SDL_SetTextureAlphaMod(art.get(),255);
}

void StartMenu::drawReturnPrompt(int w,int h) {
    const Layout layout(w,h,false);
    dimBackground();
    const auto card=layout.box(0,135,256,122);
    SDL_RenderTexture(renderer,returnArt.get(),nullptr,&card);
    const int size=std::max(1,int(std::round(2*layout.scale)));
    ButtonSkin::label(renderer,layout.box(0,128,226,21),i18n::tr("ZURUECK ZUM HAUPTMENUE?"),ButtonSkin::Normal,size);
    const int buttonSize=std::max(1,int(std::round(1.2f*layout.scale)));
    for (auto choice:{ReturnChoice::Resume,ReturnChoice::Leave}) {
        const bool exit=choice==ReturnChoice::Leave;
        const auto box=layout.returnButton(exit);
        const auto state=buttons.state(box,choice==returnChoice);
        ButtonSkin::draw(renderer,box,state,layout.scale);
        ButtonSkin::label(renderer,box,exit?i18n::tr("HAUPTMENUE"):i18n::tr("WEITERSPIELEN"),state,buttonSize);
    }
}

void StartMenu::render(double fps) {
    int w,h;
    Display::size(renderer,&w,&h);
    if (pending) {
        drawLoading(w,h);
        if (lan) lan->publish(renderer,false,-1);
        return;
    }
    if (game) {
        game->render(fps);
        if (lan) lan->publish(renderer,game->combatMusic(),game->villageNight());
        if (returnChoice!=ReturnChoice::Closed) drawReturnPrompt(w,h);
        return;
    }
    if (lan && lan->state()==LanSession::Playing) return lan->display(renderer,w,h);
    backdrop(w,h);
    Layout layout(w,h);
    auto label=[&](const std::string& value,float x,float y,float size,SDL_Color color,float width=300) {
        const auto center=layout.box(x,y,0,0);
        int px=std::max(1,int(std::round(size*std::sqrt(layout.scale*layout.pitch))));
        Text font(px,ink,1,renderer);
        font.fitLabel(value,width*layout.scale,8*size*layout.pitch,px);
        px=font.getScale();
        const auto left=std::round(center.x-font.measureTextWidth(value)/2.f);
        const auto top=std::round(center.y-font.labelHeight(value)/2.f);
        const float depth=std::max(1.f,std::round(px*.55f));
        font.drawText(left,top+depth,value,false);
        if (px>=4) {
            font.drawText(left-depth,top,value,false);
            font.drawText(left+depth,top,value,false);
            font.drawText(left,top-depth,value,false);
        }
        font.setColor(color);
        font.drawText(left,top,value,false);
    };
    auto paint=[&](SDL_FRect source,SDL_FRect destination) {
        SDL_RenderTexture(renderer,art.get(),&source,&destination);
    };
    const auto icon=[&](int index,float x,float y,float side) {
        const SDL_FRect src{16.f*index,0,16,16},dst=layout.box(x,y,side,side);
        SDL_RenderTexture(renderer,worldArt.get(),&src,&dst);
    };
    const auto entries=items();
    if (page==Home) {
        const auto emblem=layout.box(0,32,120,48);
        SDL_RenderTexture(renderer,crest.get(),nullptr,&emblem);
        const auto title=layout.box(0,77,276,36);
        SDL_RenderTexture(renderer,logo.get(),nullptr,&title);
        if (focus==Story) label(i18n::tr("DEIN DORF   MIT GESCHICHTE"),0,243,1,ivory);
    } else {
        const SDL_FRect source{0,73,32,32},panel=layout.control(0,134,288,260);
        SDL_RenderTexture9Grid(renderer,art.get(),&source,4,4,4,5,layout.scale,&panel);
        if (page==Worlds) {
            label(i18n::tr("MEINE WELTEN"),0,24,2,gold);
            if (worlds.empty()) {
                icon(0,0,91,48);
                label(i18n::tr("NOCH KEINE WELTEN"),0,134,1.5f,ivory);
                label(i18n::tr("LEGE DEINE ERSTE WELT AN"),0,151,1,gold);
            } else {
                label(i18n::tr("SPIELEN"),-57,40,1,ivory);
                label(i18n::tr("SEED KOPIEREN"),57,40,1,ivory);
                if (int(worlds.size())>pageSize)
                    label(std::to_string(firstWorld/pageSize+1)+" / "+
                          std::to_string((worlds.size()+pageSize-1)/pageSize),0,188,1,ivory);
                if (status.empty() && entries[focus].action==EditWorld)
                    label(i18n::tr("UMBENENNEN ODER LOESCHEN"),0,208,1,gold);
            }
        } else if (page==WorldForm) {
            label(editing<0 ? i18n::tr("NEUE WELT") : i18n::tr("WELT BEARBEITEN"),0,25,2,gold);
            label(i18n::tr("NAME DER WELT"),0,51,1,ivory);
            if (editing<0) {
                label("SEED",-54,102,1,ivory);
                label(i18n::tr("ZUFALL"),29,102,1,ivory);
                if (status.empty()) label(i18n::tr("GLEICHER SEED   GLEICHE KARTE"),0,155,1,gold);
            } else label("SEED   "+seedText,0,120,1,ivory);
        } else if (page==WorldDeletion) {
            const auto& world=worlds[editing];
            label(i18n::tr("WELT LOESCHEN?"),0,36,2,gold);
            label(SoloWorld::display(world.name),0,78,2,ivory,244);
            label("SEED   "+std::to_string(world.seed),0,99,1,ivory);
            label(i18n::tr("ALLE DOERFER UND SICHERUNGEN"),0,134,1.25f,gold);
            label(i18n::tr("GEHEN DAUERHAFT VERLOREN."),0,149,1.25f,gold);
        } else if (page==Outputs) {
            const int active=audio ? audio->activeOutput() : -1;
            label(i18n::tr("TONAUSGABE"),0,20,2,gold);
            if (active>=0) label(outputLabel(audio->outputs()[active]),0,38,1,ivory,250);
            if (outputCount()>outputsPerPage)
                label(std::to_string(1+firstOutput/outputsPerPage)+" / "+
                      std::to_string((outputCount()+outputsPerPage-1)/outputsPerPage),0,183,1,ivory);
            if (status.empty()) {
                const auto& s=owner.settings;
                const char* hint=active<0 ? i18n::tr("KEIN AUDIOGERAET") :
                    !s.volume[0] ? i18n::tr("GESAMTLAUTSTAERKE IST STUMM") :
                    !s.volume[1] ? i18n::tr("MUSIK IST STUMM") :
                    !active && !s.audioDevice.empty() ? i18n::tr("GERAET FEHLT - SYSTEMSTANDARD AKTIV") :
                    i18n::tr("LAUTSPRECHER ZEIGT AKTIVE AUSGABE");
                label(hint,0,208,1,gold,250);
            }
        } else if (page==Settings) {
            label(i18n::tr("EINSTELLUNGEN"),0,19,2,gold);
            label(i18n::tr("GRAFIK"),-98,41,1,ivory,50);
            label(i18n::tr("SPRACHE"),29,41,1,ivory,48);
            for (int i=0;i<4;++i) label(i18n::tr(direction[i]),(i-1.5f)*63,140,1,ivory,58);
            for (int i=0;i<GameSettings::ShortcutCount;++i)
                label(i18n::tr(commands[i]),(i-2.f)*50,173,1,ivory,48);
            if (status.empty() && binding==-1) {
                if (focus==0 && owner.settings.quality==GameSettings::Economy)
                    label(i18n::tr("SPARSAM   RUHIGES WASSER UND WENIGER DETAILS"),0,211,1,gold,248);
                if (entries[focus].action==Rate) label(valueInput ? i18n::tr("30-500 FPS   ENTER OK   ESC ABBRUCH") :
                    i18n::tr("30-500 FPS   DOPPELKLICK AUF ZAHL"),0,211,1,gold,248);
                else if (entries[focus].isSlider()) label(valueInput ? i18n::tr("0-100 %   ENTER OK   ESC ABBRUCH") :
                    i18n::tr("0-100 %   DOPPELKLICK AUF ZAHL"),0,211,1,gold,248);
            }
        } else if (page==Multiplayer) {
            label(i18n::tr("MEHRSPIELER"),0,24,2,gold);
            label(i18n::tr("TESTWELTEN   LOKAL"),0,48,1,ivory);
            label(i18n::tr("LAN   GETEILTES DORF"),0,143,1,ivory);
        } else {
            label(page==Direct?i18n::tr("DIREKT BEITRETEN"):i18n::tr("LAN SPIEL"),0,35,2,gold,245);
            label(i18n::tr("GEMEINSAME KAMERA UND TRUPPEN"),0,56,1,ivory);
            if (page==Direct) {
                label(i18n::tr("IP DES GASTGEBERS"),0,83,1,ivory);
                label(i18n::tr("STANDARDPORT 37241"),0,126,1,gold);
            } else {
                const auto state=lan->state();
                label(state==LanSession::Request?i18n::tr("ANFRAGE VON"):state==LanSession::Listening?i18n::tr("DEINE LAN ADRESSE"):i18n::tr("VERBINDE MIT"),0,85,1,ivory);
                label(lan->address(),0,108,2,gold,240);
                label(state==LanSession::Request?i18n::tr("NUR VERTRAUTE SPIELER ZULASSEN"):i18n::tr("WARTE AUF MITSPIELER"),0,134,1,ivory);
                label(i18n::tr("DER GASTGEBER SPEICHERT"),0,187,1,ivory);
            }
        }
    }
    for (int i=0;i<static_cast<int>(entries.size());++i) {
        const auto& item=entries[i];
        const bool main=page==Home;
        const float x=(item.bounds.x+item.bounds.w*.5f-layout.x)/layout.scale;
        const float y=(item.bounds.y+item.bounds.h*.5f-layout.y)/layout.pitch+134;
        if (item.isSlider()) {
            const bool rate=item.action==Rate;
            const auto rowY=y+1;
            label(i18n::tr(sliderNames[item.action-Rate]),-101,rowY,1,ivory,58);
            auto box=item.valueBox;
            const bool editingValue=valueInput && valueInput->action==item.action;
            const auto state=buttons.state(box,focus==i);
            const float edge=std::max(1.f,std::floor(layout.scale));
            ButtonSkin::draw(renderer,box,state,edge);
            box.h-=2*edge; // Centre the digits above the lower bevel.
            const bool cursor=editingValue && std::fmod(clock,1.)<.6;
            ButtonSkin::label(renderer,box,editingValue ? valueInput->text+(cursor?"|":"") : item.label,
                              state,std::max(2,int(std::round(layout.scale))));

            auto track=sliderTrack(item.bounds);
            const float fraction=rate ? ratePosition(owner.settings.fps) : owner.settings.volume[item.action-Master]/100.f;
            const float fill=std::round(track.w*fraction);
            const SDL_FRect empty{0,0,120,11},full{0,11,std::round(120*fraction),11};
            track.y-=std::round(layout.scale);
            track.h=std::round(11*layout.scale);
            auto* sheet=rate ? rateArt.get() : volumeArt.get();
            SDL_RenderTexture(renderer,sheet,&empty,&track);
            track.w=fill;
            if (full.w>0 && fill>0) SDL_RenderTexture(renderer,sheet,&full,&track);
            auto grip=layout.box(x,rowY,11,15);
            grip.x=std::round(track.x+fill-grip.w*.5f);
            paint({focus==i ? 148.f : 135.f,108,11,15},grip);
            continue;
        }
        const auto state=buttons.state(item.bounds,focus==i);
        ButtonSkin::draw(renderer,item.bounds,state,layout.scale);
        const auto tint=state==ButtonSkin::Normal ? ivory : gold;
        if (item.action==Output || item.action==AudioMenu) {
            const bool menu=item.action==AudioMenu;
            const bool marked=menu || firstOutput+i==audio->activeOutput();
            if (marked) {
                const auto dst=layout.box(x-(menu?36:115),y,14,14);
                SDL_RenderTexture(renderer,speaker.get(),nullptr,&dst);
            }
            label(item.label,x+(menu?9:5),y,menu?1.f:1.25f,marked ? gold : tint,menu?65.f:222.f);
            continue;
        }
        if (item.action==OpenWorld || item.action==CopySeed) {
            const bool copy=item.action==CopySeed;
            icon(copy?1:0,x-(copy?23:51),y,14);
            label(copy ? item.label : SoloWorld::display(item.label),x+8,y,copy?1.f:1.25f,
                  tint,copy?42.f:100.f);
            continue;
        }
        if (item.action==Roll || item.action==EditWorld) {
            icon(item.action==Roll?3:2,x,y,16);
            continue;
        }
        if (item.action==Seed || item.action==WorldName) {
            const bool cursor=focus==i && !replaceInput && std::fmod(clock,1.)<.6;
            label(item.label+(cursor?"|":""),x,y,1.5f,tint,item.bounds.w/layout.scale-20);
            continue;
        }
        if (main) paint({float(i*16),107,16,16},layout.box(-58,y,16,16));
        label(item.label,x+(main?7:0),y,main?1.5f:1.25f,tint,item.bounds.w/layout.scale-(main?47:23));
    }
    if (!status.empty()) {
        const float y=page==Home?248.f:page==Settings?211.f:page==Worlds || page==Outputs?208.f:
                      page==WorldForm?155.f:page==Multiplayer?206.f:183.f;
        label(status,0,y,1,gold,245);
    }
}
