#include "scene_factory.h"
#include "scene_manager.h"
#include "engine/ui/text.h"
#include "engine/view/character_animation.h"
#include "game/model/fourth_beat.h"
#include "game/view/strategy_atlas.h"
#include <fstream>
#include <sstream>

namespace {
using Tale=FourthBeat;
using C=StrategyCampaign;
constexpr SDL_Color ivory{255,248,213,255}, gold{255,206,100,255}, mint{111,239,205,255};
constexpr float stops[]{64,192,320,448,672};

struct Layout {
    int w,h;
    float x,y,s;
    explicit Layout(SDL_Renderer* renderer) {
        SDL_GetRenderOutputSize(renderer,&w,&h);
        s=std::max(.1f,std::min(w/480.f,h/270.f));
        x=(w-480*s)*.5f;
        y=(h-270*s)*.5f;
    }
    SDL_FRect box(float left,float top,float width,float height) const {
        return {std::round(x+left*s),std::round(y+top*s),std::round(width*s),std::round(height*s)};
    }
    SDL_FRect button(int i,int count) const {
        if (i==3) return box(339,1,82,20);
        if (i==4) return box(425,1,54,20);
        const float span=std::min(216.f,456.f/count);
        return box(240+span*(i-count*.5f)+2,241,span-4,26);
    }
};

class StoryScene final : public Scene {
    using Texture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    SDL_Renderer* renderer;
    SceneManager& owner;
    Texture art,menu;
    CharacterAnimation hero;
    StrategySprites::Atlas marshal,bee,golem;
    Tale tale;
    float clock=0,age=0,walk=0;
    int focus=0;
    bool saveFailed=false;

    float goal() const { return stops[tale.station]-38; }
    float camera() const { return std::clamp(walk+38-160,0.f,512.f); }
    int count() const { return tale.exploring()?3:tale.line().second?2:1; }
    bool buttonVisible(int i) const {
        if (i>=3) return true;
        if (!tale.exploring()) return i<count();
        return i==1 || (i==0 && tale.station>0) || (i==2 && tale.station<Tale::generator);
    }
    void save() {
        if (owner.villageDirectory.empty()) return;
        const auto path=owner.villageDirectory/"pulse.txt";
        auto temp=path;
        temp+=".tmp";
        std::ofstream out(temp);
        tale.write(out);
        out.close();
        std::error_code error;
        if (out) std::filesystem::rename(temp,path,error);
        saveFailed=!out || error;
    }

    void select(int option) {
        if (option==4 || (tale.ended() && !option)) {
            owner.menuRequested=true;
            return;
        }
        if (option==3) {
            owner.replaceAfterEvent(makeWorldScene(renderer,owner));
            return;
        }
        const auto before=tale.step;
        tale.choose(option);
        if (before!=tale.step) {
            age=0;
            if (tale.step==Tale::Clash || tale.step==Tale::Repeat ||
                tale.step==Tale::Rattle)
                hero.playAttack(false,{1,0},1.35f);
            if (tale.step==Tale::Workshop) walk=goal();
        }
        focus=tale.exploring()?1:0;
        save();
    }

    void stage(const Layout& l);
    void panel(const Layout& l);
    void label(const std::string& value,SDL_FRect box,float size,SDL_Color color,bool center=false);
public:
    StoryScene(SDL_Renderer* r, SceneManager& sm)
        : renderer(r),owner(sm),art(FigureAnimations::load(r,"assets/story_works.png"),SDL_DestroyTexture),
          menu(FigureAnimations::load(r,"assets/menu.png"),SDL_DestroyTexture),hero(r),
          marshal(r,C::DarkMarshal),bee(r,C::Bee),golem(r,C::Guard) {
        if (!sm.villageDirectory.empty()) {
            std::ifstream in(sm.villageDirectory/"pulse.txt");
            if (in) tale.read(in);
        }
        focus=tale.exploring()?1:0;
        walk=goal();
        hero.faceWhileIdle(1);
    }
    void handleEvent(SDL_Event& event) override;
    void update(double dt) override {
        const float elapsed=std::clamp(float(dt),0.f,.25f);
        clock+=elapsed;
        // Match the jump apex to beam release and heel impact, after the wind-up.
        const float takeoff=tale.step==Tale::Ray?.55f:.38f;
        if ((tale.step==Tale::Ray || tale.step==Tale::Stomp) && age<takeoff && age+elapsed>=takeoff)
            hero.jump();
        age+=elapsed;
        const float delta=tale.inLab() ? std::clamp(goal()-walk,-104*elapsed,104*elapsed) : 0;
        walk+=delta;
        hero.update(elapsed,delta,0,std::abs(delta));
        if (delta<0 && walk==goal()) hero.faceWhileIdle(1);
        for (auto* actor:{&marshal,&bee,&golem}) actor->update(elapsed);
    }
    void render(double) override {
        SDL_SetRenderDrawColor(renderer,8,15,32,255);
        SDL_RenderClear(renderer);
        Layout layout(renderer);
        stage(layout);
        panel(layout);
    }
};

void StoryScene::handleEvent(SDL_Event& e) {
    if (e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        const auto key=e.key.scancode;
        if (key==SDL_SCANCODE_ESCAPE) return select(4);
        const bool left=key==SDL_SCANCODE_LEFT || key==owner.settings.camera[1];
        const bool right=key==SDL_SCANCODE_RIGHT || key==owner.settings.camera[3];
        if (left || right) {
            if (tale.exploring()) {
                if (buttonVisible(left?0:2)) select(left?0:2);
                return;
            }
            focus=(focus+(left?-1:1)+count())%count();
        } else if (key==SDL_SCANCODE_RETURN || key==SDL_SCANCODE_KP_ENTER || key==SDL_SCANCODE_SPACE)
            select(focus);
        return;
    }
    const Layout l(renderer);
    SDL_FPoint point;
    const bool hover=e.type==SDL_EVENT_MOUSE_MOTION;
    if (hover && e.motion.which!=SDL_TOUCH_MOUSEID) point={e.motion.x,e.motion.y};
    else if (e.type==SDL_EVENT_MOUSE_BUTTON_UP && e.button.which!=SDL_TOUCH_MOUSEID &&
             e.button.button==SDL_BUTTON_LEFT) point={e.button.x,e.button.y};
    else if (e.type==SDL_EVENT_FINGER_UP) point={e.tfinger.x*l.w,e.tfinger.y*l.h};
    else return;
    for (int i=0;i<5;++i) {
        if (!buttonVisible(i)) continue;
        const auto box=l.button(i,count());
        if (!SDL_PointInRectFloat(&point,&box)) continue;
        if (hover) {
            if (i<3) focus=i;
        } else select(i);
        return;
    }
    const auto room=l.box(0,22,480,160);
    if (!hover && tale.exploring() && SDL_PointInRectFloat(&point,&room)) {
        const float x=camera()+(point.x-room.x)/(l.s*1.5f);
        const int to=std::min(int(x/128),Tale::generator);
        if (to==tale.station) return select(1);
        tale.station=to;
        focus=1;
        save();
    }
}

void StoryScene::stage(const Layout& l) {
    const auto box=l.box(0,22,480,160);
    const SDL_Rect clip{int(box.x),int(box.y),int(box.w),int(box.h)};
    SDL_SetRenderClipRect(renderer,&clip);
    // The four cradles are arranged by sibling, not by the dates of the machines.
    if (tale.step==Tale::Scar || tale.step==Tale::Memory || (tale.step==Tale::Repeat && age>=1.35f)) {
        constexpr float cradle[]{44,194,119,269};
        const bool memory=tale.step==Tale::Memory;
        const float t=std::min(age/3.f,1.f);
        const float width=(memory?140.f:320.f)-std::round(20*t*(2-t));
        const float height=std::round(width/3);
        const float center=memory?cradle[tale.station]:160;
        const SDL_FRect src{std::clamp(center-width/2,0.f,320-width),896+58-height/2,width,height};
        SDL_RenderTexture(renderer,art.get(),&src,&box);
        SDL_SetRenderClipRect(renderer,nullptr);
        return;
    }
    const float s=box.w/320;
    const bool lab=tale.inLab(), lift=tale.step>=Tale::Shaft && tale.step<=Tale::Descent;
    const bool core=tale.step>=Tale::Door && tale.step!=Tale::Silence;
    const float cam=lab?camera():core?512:0;
    const auto point=[&](float x,float y) {
        return SDL_FPoint{std::round(box.x+(x-cam)*s),std::round(box.y+(y-9)*s)};
    };
    const auto image=[&](SDL_FRect src,float x,float y) {
        const auto top=point(x,y);
        const SDL_FRect dst{top.x,top.y,std::round(src.w*s),std::round(src.h*s)};
        SDL_RenderTexture(renderer,art.get(),&src,&dst);
    };
    if (lab || core) {
        if (cam<512) image({0,256,512,128},0,0);
        if (cam>192) {
            image({0,384,320,128},512,0);
            image({0,float(512+32*(int(clock/.14f)%8)),32,32},656,35);
        }
    } else image({0,lift?128.f:tale.step==Tale::Silence?768.f:0.f,320,128},0,0);

    const bool group=lift || core || tale.ended();
    const float home=lab?walk:cam+(group?113.f:96.f);
    const auto foot=point(home,108);
    const auto foe=point(cam+(group?181.f:228.f),106);
    const auto rock=point(cam+266,107);
    const auto actor=[&](StrategySprites::Atlas& atlas,C::Kind kind,SDL_FPoint anchor,bool attacking) {
        C::Entity e;
        e.kind=kind;
        // The camp sheet stores the marshal only in its second faction.
        // This is a sprite selector even after he has joined the party.
        e.enemy=kind==C::DarkMarshal;
        StrategySprites::UnitMotion motion;
        motion.heading={(kind==C::Bee && tale.step!=Tale::Needle) || (kind==C::DarkMarshal && lift) ? 1.f:-1.f,0};
        if (kind==C::Guard) motion.look=TroopLook::Brummfels;
        if (attacking && age<1.6f) {
            motion.clip=StrategySprites::UnitClip::Attack;
            motion.phase=age/1.6f;
            motion.attackVariant=kind==C::DarkMarshal?3:0;
            motion.missed=!core;
            motion.attackTarget=core?point(672,51):SDL_FPoint{foot.x,foot.y-9*s};
        }
        if (kind!=C::Bee) CharacterAnimation::renderGroundShadow(renderer,anchor,kind==C::Guard?2*s:s);
        atlas.draw(renderer,e,anchor,s*2,{255,255,255,255},motion);
    };
    if (group) actor(golem,C::Guard,rock,tale.step==Tale::Stomp || tale.step==Tale::Circuit);
    if (!lab && tale.step>=Tale::Order)
        actor(marshal,C::DarkMarshal,foe,tale.step==Tale::Ray || tale.step==Tale::Signal);
    if (tale.step>=Tale::Needle && !lab)
        actor(bee,C::Bee,point(cam+(tale.step==Tale::Needle?201.f:49.f),82),false);
    hero.render(renderer,foot.x-32*s,foot.y-58*s,2*s);
    if (tale.step==Tale::Clash || tale.step==Tale::Repeat || tale.step==Tale::Rattle)
        hero.renderImpact(renderer,foot,tale.step==Tale::Rattle?rock:foe,26,s);
    SDL_SetRenderClipRect(renderer,nullptr);
}

void StoryScene::label(const std::string& value,SDL_FRect box,float size,SDL_Color color,bool center) {
    int px=std::max(1,int(std::round(size)));
    Text text(px,color,1,renderer);
    while (px>1 && text.measureTextWidth(value)>box.w-6) text.setScale(--px);
    const float x=center?box.x+(box.w-text.measureTextWidth(value))/2:box.x;
    text.drawText(std::round(x),std::round(box.y+(box.h-text.lineHeight())/2),value,false);
}

void StoryScene::panel(const Layout& l) {
    const auto line=tale.line();
    const float s=l.s;
    const auto background=l.box(0,182,480,88);
    const SDL_FRect src{0,73,32,32};
    SDL_RenderTexture9Grid(renderer,menu.get(),&src,4,4,4,5,s,&background);
    const char* chapter=tale.ended()?"EPILOG":tale.step>=Tale::Door?"IV   DAS HERZ":
        tale.inLab()?"III   WERK NULL":tale.step>=Tale::Shaft?"II   DER SCHACHT":"I   DAS GLASHAUS";
    label(saveFailed?"SPEICHERN FEHLGESCHLAGEN":chapter,l.box(8,0,225,22),1.65f*s,gold);
    if (tale.step>=Tale::Workshop)
        label("SPUREN  "+std::to_string(tale.found())+"/4",l.box(246,0,90,22),1.4f*s,mint);
    label(line.voice,l.box(12,186,442,16),1.65f*s,mint);
    const auto body=l.box(12,203,456,35);
    int px=std::max(1,int(std::round(s*1.65f)));
    Text font(px,ivory,1,renderer);
    std::vector<std::string> lines;
    int pitch;
    do {
        lines.clear();
        font.setScale(px);
        std::istringstream input(line.words);
        for (std::string word;input>>word;) {
            if (lines.empty() || font.measureTextWidth(lines.back()+" "+word)>body.w)
                lines.push_back(word);
            else lines.back()+=" "+word;
        }
        pitch=(lines.size()*7-2)*px<=body.h?7*px:6*px;
        if (px==1 || (lines.size()-1)*pitch+5*px<=body.h) break;
        --px;
    } while (true);
    float y=body.y;
    for (const auto& words:lines) {
        font.drawText(body.x,y,words,false);
        y+=pitch;
    }

    const auto button=[&](int i,const char* text) {
        const auto bounds=l.button(i,count());
        const SDL_FRect image{0, i==focus?24.f:i>=3?48.f:0.f,160,24};
        SDL_RenderTexture9Grid(renderer,menu.get(),&image,12,12,6,6,s,&bounds);
        label(text,bounds,(i>=3?1.15f:1.55f)*s,i==focus?gold:ivory,true);
    };
    button(3,"FREIE WELT");
    button(4,"MENUE");
    if (tale.exploring()) {
        if (buttonVisible(0)) button(0,"< ZURUECK");
        button(1,tale.visited()?"ERNEUT ANSEHEN":line.first);
        if (buttonVisible(2)) button(2,"WEITER >");
    } else {
        button(0,line.first);
        if (line.second) button(1,line.second);
    }
}
} // namespace

std::unique_ptr<Scene> makeStoryScene(SDL_Renderer* renderer, SceneManager& scenes) {
    return std::make_unique<StoryScene>(renderer,scenes);
}
