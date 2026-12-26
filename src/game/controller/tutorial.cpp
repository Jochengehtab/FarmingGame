#include "tutorial.h"
#include "game/view/world_renderer.h"
#include <limits>

namespace {
constexpr SDL_Color gold{255,201,88,255}, paper{255,244,218,255}, mint{119,228,190,255};
constexpr SDL_Color ink{22,28,47,255};

SDL_FRect around(SDL_FPoint p, float w, float h) {
    return {p.x-w/2,p.y-h/2,w,h};
}

SDL_FPoint center(SDL_FRect box) {
    return {box.x+box.w/2,box.y+box.h/2};
}

void fill(SDL_Renderer* renderer, SDL_FRect rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
    SDL_RenderFillRect(renderer,&rect);
}

void brackets(SDL_Renderer* renderer, SDL_FRect box, float size) {
    const float arm=std::min({size*5,box.w/3,box.h/3});
    for (bool right : {false,true}) for (bool bottom : {false,true}) {
        const float x=right ? box.x+box.w-size : box.x;
        const float y=bottom ? box.y+box.h-size : box.y;
        for (float pad : {1.f,0.f}) {
            const auto color=pad ? ink : gold;
            fill(renderer,{x-pad,y-(bottom?arm-size:0)-pad,size+2*pad,arm+2*pad},color);
            fill(renderer,{x-(right?arm-size:0)-pad,y-pad,arm+2*pad,size+2*pad},color);
        }
    }
}
} // namespace

Tutorial::Tutorial(SDL_Renderer* r, const WorldModel& world, Camera start, const GameSettings& settings)
    : renderer(r), village(r,preview,Selection{}), mapStart(start), from(start) {
    const auto key=[&](GameSettings::Shortcut action) {
        return std::string(GameSettings::keyName(settings.shortcuts[action]));
    };
    std::string cameraKeys;
    for (auto code:settings.camera) cameraKeys+=GameSettings::keyName(code);
    lessons=std::to_array<Lesson>({
        {"Deine Weltkarte", "Ein Klick auf die Welt oeffnet die Gebietskarte.",
         "Wir besuchen ein Beispieldorf. Dein Spielstand bleibt erhalten."},
        {"Dein Zuhause", "Bewege die Kamera mit "+cameraKeys+".",
         "Das Mausrad zoomt. Die gruene Fahne zeigt dein Rathaus."},
        {"Der Blumenheld", "Mit den Pfeiltasten steuerst du den Helden.",
         "Mit der Leertaste springst du. Im Wasser schwimmst du."},
        {"Truppen befehligen", "Klicke eine Figur an oder ziehe einen Rahmen um mehrere.",
         "Klicke zum Laufen auf den Boden und zum Angriff auf einen Feind."},
        {"Erz aus der Mine", "Die Mine baut automatisch Erz ab.",
         "Oben neben dem Erzsymbol steht dein Vorrat."},
        {"Der Weg des Erzes", "Die Lore bringt Erz von der Mine zum Erzlager.",
         "Du bekommst auch Erz, wenn die Lore an einer Weiche wartet."},
        {"Verluste ersetzen", "Oeffne die Kaserne im Dorfmenue oder mit "+key(GameSettings::Barracks)+".",
         key(GameSettings::Village)+" zeigt Leben und Ausbaustufen deiner Gebaeude."},
        {"Minen und Wachtuerme", "Mit "+key(GameSettings::Build)+" baust du Minen, Tuerme, Mauern und Bauhuetten.",
         "Schicke Bauarbeiter auf den Boden oder zum Reparieren an ein Gebaeude."},
        {"Unterwegs zum Handel", "Der Haendler bringt Erz zur Muehle und kehrt mit Korn zurueck.",
         "Oeffne mit "+key(GameSettings::Trade)+" den Handel und folge ihm auf seiner Route."},
        {"Vom Hof zum Markt", "Mit 8 Korn und 35 Erz baust du unter HANDEL den Markt.",
         "Das schaltet die Route zum Saegewerk frei."},
        {"Der dunkle Marschall", "Die violette Fahne zeigt das Dorf des Marschalls.",
         "Ohne Erzlager erhaelt der Marschall kein neues Erz."},
        {"Brummfels", "Die orange Fahne zeigt Brummfels. Weiche seinen Stampfern aus.",
         "Beide Anfuehrer bleiben nach ihrer Niederlage besiegt."},
        {"Du bist bereit", "FERTIG bringt dich zu deiner Weltkarte zurueck.",
         "Waehle ein Gebiet. "+key(GameSettings::Village)+" zeigt dein Dorf, "+key(GameSettings::Map)+" die Lage."}
    });
    village.camera=start;
    const auto& selection=world.getSelection();
    if (selection.active) {
        mapPoint={selection.x+PIXEL_SIZE*.5f,selection.y+PIXEL_SIZE*.5f};
        return;
    }
    int w,h;
    SDL_GetRenderOutputSize(r,&w,&h);
    const auto p=start.screenToWorld(w/2,h/2);
    // Find a nearby land pixel without modifying the player's selection.
    float best=std::numeric_limits<float>::max();
    for (int y=PIXEL_SIZE/2;y<MAP_HEIGHT;y+=PIXEL_SIZE) for (int x=PIXEL_SIZE/2;x<MAP_WIDTH;x+=PIXEL_SIZE) {
        const float dx=static_cast<float>(x-p.x), dy=static_cast<float>(y-p.y);
        if (dx*dx+dy*dy<best && world.getWaterKindAt(float(x),float(y))==WorldModel::WaterKind::None) {
            best=dx*dx+dy*dy;
            mapPoint={static_cast<float>(x),static_cast<float>(y)};
        }
    }
}

Tutorial::Layout Tutorial::layout(int width, int height) const {
    const auto hud=VillagePanel::layout(width,height);
    const float top=stop==Map ? 0.f : hud.menu().y+hud.menu().h+6;
    const int font=std::clamp(std::min(width/310,height/230),height>=360 ? 2 : 1,4);
    const float s=static_cast<float>(font);
    const float gap=3*s;
    const float w=std::min(width-2*gap,376*s);
    const float buttonH=std::max(32.f,16*s);
    Layout ui{};
    const Text text(font,paper,1,renderer);
    for (auto rest : {lessons[stop].first,lessons[stop].second}) {
        while (text.measureTextWidth(rest)>w-14*s) {
            auto cut=rest.rfind(' ');
            while (cut!=std::string::npos && text.measureTextWidth(rest.substr(0,cut))>w-14*s)
                cut=rest.rfind(' ',cut-1);
            if (cut==std::string::npos) break;
            ui.lines.push_back(rest.substr(0,cut));
            rest.erase(0,cut+1);
        }
        ui.lines.push_back(rest);
    }
    const float h=buttonH+(33+9.f*ui.lines.size())*s;
    const SDL_FRect card{std::floor((width-w)/2),height-h-gap,w,h};
    const float step=(w-3*gap)/3;
    ui.card=card;
    ui.top=top;
    ui.font=font;
    for (int i=0;i<3;++i)
        ui.buttons[i]={card.x+2*gap+i*step,card.y+h-buttonH-2*gap,step-gap,buttonH};
    ui.buttons[Close]={card.x+w-buttonH-gap,card.y+gap,buttonH,buttonH};
    return ui;
}

void Tutorial::go(Stop page) {
    from=village.camera;
    if (page==Map) from=mapStart;
    else if (stop==Map) {
        int w,h;
        SDL_GetRenderOutputSize(renderer,&w,&h);
        const auto home=village.projectFoot(village.houses[0]);
        const float z=std::min(w/550.f,h/480.f);
        from={z,w*.5f-home.x*z,h*.38f-home.y*z};
    }
    stop=page;
    elapsed=0;
    pressed=None;
    finger.reset();
    village.selected.clear();
    if (stop==Hero || stop==Squad) village.selected.insert(0);
    if (stop==Squad) {
        const auto hero=village.player->getFootPosition();
        for (std::size_t i=0;i<village.defenders.size();++i) {
            const auto foot=village.defenders[i].position;
            if (std::hypot(foot.x-hero.x,foot.y-hero.y)<135) village.selected.insert(i+1);
        }
    }
    village.panel.trading=stop==Trade || stop==Mill;
    if (stop==Trade) {
        // Even when skipping straight here, show the first real trading trip.
        for (int i=0;i<20 && !village.supplies.economy().trade().merchant(0).away();++i)
            village.supplies.update(1,village.bases,village.skeleton);
    }
}

bool Tutorial::act(Action action) {
    if (action==Close || (action==Next && stop==Ready)) return true;
    if (action==Back && stop!=Map) go(static_cast<Stop>(stop-1));
    if (action==Next) go(static_cast<Stop>(stop+1));
    if (action==Play) {
        if (stop==Ready) {
            paused=false;
            go(Map);
        } else paused=!paused;
    }
    return false;
}

bool Tutorial::handleEvent(const SDL_Event& event) {
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
        pressed=None;
        finger.reset();
        paused=true;
    }
    if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        switch (event.key.scancode) {
            case SDL_SCANCODE_ESCAPE: return true;
            case SDL_SCANCODE_LEFT: return act(Back);
            case SDL_SCANCODE_RIGHT:
            case SDL_SCANCODE_RETURN: return act(Next);
            case SDL_SCANCODE_SPACE: return act(Play);
            default: break;
        }
    }
    const bool mouse=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_UP;
    const bool touch=event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_UP ||
                     event.type==SDL_EVENT_FINGER_CANCELED;
    if (!mouse && !touch) return false;
    if (mouse && (event.button.which==SDL_TOUCH_MOUSEID || event.button.button!=SDL_BUTTON_LEFT || finger))
        return false;
    if (touch && finger && event.tfinger.fingerID!=*finger) return false;
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    const auto ui=layout(w,h);
    const SDL_FPoint point=mouse ? SDL_FPoint{event.button.x,event.button.y}
                                 : SDL_FPoint{event.tfinger.x*w,event.tfinger.y*h};
    Action hit=None;
    for (auto action : {Back,Play,Next,Close})
        if (SDL_PointInRectFloat(&point,&ui.buttons[action])) hit=action;
    if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_FINGER_DOWN) {
        if (pressed==None && hit!=None) {
            pressed=hit;
            if (touch) finger=event.tfinger.fingerID;
        }
    } else if (touch==finger.has_value()) {
        const bool click=hit!=None && pressed==hit && event.type!=SDL_EVENT_FINGER_CANCELED;
        pressed=None;
        finger.reset();
        if (click) return act(hit);
    }
    return false;
}

void Tutorial::update(double dt, WorldRenderer& world) {
    const double tick=std::clamp(dt,0.,.25);
    if (!paused && pressed==None) {
        if (stop==Hero && elapsed<4 && elapsed+tick>=4) village.player->jump();
        if (stop==Map) world.update(tick);
        else village.updateVillage(tick);
        elapsed+=tick;
        if (elapsed+1e-7>=duration && stop!=Ready) {
            const double remainder=std::max(0.,elapsed-duration);
            go(static_cast<Stop>(stop+1));
            elapsed=remainder;
        }
    } else if (elapsed<travel) {
        // A paused tour still settles on a manually selected subject.
        elapsed=std::min(travel,elapsed+tick);
    }
}

Tutorial::Focus Tutorial::focus(const VillagePanel::Layout& hud) {
    using C=StrategyCampaign;
    const auto fixed=[](SDL_FRect box,SDL_FRect tab={}) { return Focus{box,box,tab}; };
    if (stop==Map) return {around(mapPoint,15,15),around(mapPoint,215,95),{}};
    const auto home=village.projectFoot(village.houses[0]);
    const auto overview=around({home.x,home.y+34},315,345);
    const auto& economy=village.supplies.economy();
    switch (stop) {
        case Hero: {
            const auto foot=village.player->getVisualFootPosition();
            auto bounds=CharacterAnimation::heroBounds(foot,1);
            bounds.y-=village.player->getJumpHeight();
            return {bounds,around({foot.x,foot.y-44},60,96),{}};
        }
        case Squad: {
            auto group=CharacterAnimation::heroBounds(village.player->getVisualFootPosition(),1);
            for (std::size_t i=0;i<village.bases.allies.size();++i) {
                if (!village.selected.contains(i+1)) continue;
                const auto foot=village.projectFoot(village.defenders[i].position);
                const auto bounds=village.campArt.spriteBounds(village.bases.allies[i].kind,false,foot,2);
                SDL_GetRectUnionFloat(&group,&bounds,&group);
            }
            return fixed(group,hud.selection());
        }
        case Home:
        case Mine:
        case Barracks:
        case Build: {
            const auto kind=stop==Home ? C::Hall : stop==Mine ? C::Mine : stop==Barracks ? C::Workshop : C::Tower;
            const auto tab=stop==Home ? hud.village(0) : stop==Mine ? hud.stock() : hud.menu();
            for (const auto& building : village.bases.buildings) {
                if (building.base==0 && building.kind==kind) {
                    const auto foot=village.projectFoot(building.foot);
                    return fixed(village.campArt.spriteBounds(kind,false,foot,2),tab);
                }
            }
            break;
        }
        case Track:
            if (!village.rails.empty()) {
                const auto& rail=village.rails.front();
                const auto cart=rail.pose(economy.cart(0));
                if (cart.cell<0) break;
                const auto a=rail.pose({0,0}).point, b=rail.pose({1,0}).point;
                const auto frame=around({(a.x+b.x)/2,(a.y+b.y)/2+16},std::abs(a.x-b.x)+56,105);
                return {around({cart.point.x,cart.point.y-7},34,31),frame,hud.stock()};
            }
            break;
        case Trade:
        case Mill: {
            const auto& road=village.roads[0];
            if (road.path.points.empty()) break;
            const auto foot=village.projectFoot(stop==Mill ? road.stall : road.at(economy.trade().merchant(0).distance()));
            const auto box=stop==Mill ? around({foot.x,foot.y-35},73,85) : around({foot.x,foot.y-21},46,53);
            return fixed(box,hud.menu());
        }
        case Marshal:
        case Golem:
            for (const auto& foe : village.skeleton.fighters()) {
                if (stop==Golem ? !foe.isGolem() : foe.kind!=C::DarkMarshal) continue;
                const auto foot=village.projectFoot(foe.position);
                return fixed(village.campArt.spriteBounds(foe.kind,true,foot,2,foe.look),hud.village(foe.base));
            }
            break;
        default: break;
    }
    return {{},overview,hud.village(0)};
}

void Tutorial::render(WorldRenderer& world) {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (w<=0 || h<=0) return;
    const auto ui=layout(w,h);
    const auto target=focus(VillagePanel::layout(w,h));
    const float room=std::max(40.f,ui.card.y-ui.top);
    const SDL_FPoint anchor{w*.5f,ui.top+room*.5f};
    const SDL_FPoint start{(anchor.x-from.offsetX)/from.zoom,(anchor.y-from.offsetY)/from.zoom};
    const auto end=center(target.frame);
    const float zoom=std::min({(w*.82f)/target.frame.w,(room*.72f)/target.frame.h,5.f});
    const float t=static_cast<float>(std::min(1.,elapsed/travel));
    const float u=t*t*(3-2*t);
    // Interpolate the visible span so that longer trips pull back before zooming in again.
    const float span=std::max(std::abs(end.x-start.x)/w,std::abs(end.y-start.y)/room);
    auto& camera=village.camera;
    camera.zoom=1/std::max(.08f,std::lerp(1/from.zoom,1/zoom,u)+2*u*(1-u)*span);
    camera.offsetX=anchor.x-std::lerp(start.x,end.x,u)*camera.zoom;
    camera.offsetY=anchor.y-std::lerp(start.y,end.y,u)*camera.zoom;

    if (stop==Map) world.render(camera.zoom,camera.offsetX,camera.offsetY);
    else {
        village.renderVillage(w,h);
        // Keep the real village controls visible without letting the demo issue orders.
        VillagePanel{}.render(renderer,village.campArt,village.supplies,village.actionIcons.get(),
                              village.selected.size(),w,h,{},&village.traders);
    }

    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    if (t>.65f && target.subject.w>0) {
        const auto& subject=target.subject;
        const SDL_FRect box{subject.x*camera.zoom+camera.offsetX,subject.y*camera.zoom+camera.offsetY,
                            subject.w*camera.zoom,subject.h*camera.zoom};
        const float gap=5+2*std::sin(static_cast<float>(elapsed)*4);
        const float thickness=static_cast<float>(std::max(2,ui.font));
        if (stop==Map) {
            const auto tile=around(center(box),PIXEL_SIZE*camera.zoom,PIXEL_SIZE*camera.zoom);
            SDL_SetRenderDrawColor(renderer,255,244,218,255);
            SDL_RenderRect(renderer,&tile);
        }
        if (stop==Squad) {
            SDL_SetRenderDrawColor(renderer,126,255,194,255);
            SDL_RenderRect(renderer,&box);
        }
        brackets(renderer,{box.x-gap,box.y-gap,box.w+2*gap,box.h+2*gap},thickness);
        const float x=std::round(box.x+box.w/2);
        for (float pad : {1.f,0.f}) for (int i=0;i<4;++i)
            fill(renderer,{x-(4-i)*thickness-pad,box.y-gap-(6-i)*thickness-pad,
                           2*(4-i)*thickness+2*pad,thickness+2*pad},pad ? ink : gold);
    }
    if (target.tab.w>0) {
        const auto tab=target.tab;
        brackets(renderer,{tab.x-3,tab.y-3,tab.w+6,tab.h+6},3);
    }
    drawCard(ui);
}

void Tutorial::drawCard(const Layout& ui) {
    const auto& lesson=lessons[stop];
    const auto card=ui.card;
    const float s=static_cast<float>(ui.font);
    const float x=card.x+7*s;
    fill(renderer,{card.x+3,card.y+4,card.w,card.h},{6,12,22,195});
    fill(renderer,card,ink);
    fill(renderer,{card.x,card.y,card.w,2*s},{59,77,91,255});
    const float progress=stop==Ready ? 1.f : static_cast<float>((int(stop)+elapsed/duration)/std::size(lessons));
    fill(renderer,{card.x,card.y,card.w*progress,2*s},mint);

    Text text(ui.font,gold,1,renderer);
    const auto label=[&](SDL_FRect box,const std::string& value,SDL_Color color,int size) {
        text.setScale(size);
        while (size>1 && text.measureTextWidth(value)>box.w-6) text.setScale(--size);
        text.setColor(color);
        const auto p=center(box);
        text.drawText(std::round(p.x-text.measureTextWidth(value)/2.f),
                      std::round(p.y-text.lineHeight()/2.f),value,false);
    };
    const auto number=std::to_string(stop+1)+"/"+std::to_string(std::size(lessons));
    text.setColor(mint);
    text.drawText(x,card.y+9*s,number,false);
    const auto titleX=x+text.measureTextWidth(number)+7*s;
    text.setScale(ui.font+1);
    if (titleX+text.measureTextWidth(lesson.title)>=ui.buttons[Close].x-6) text.setScale(ui.font);
    text.setColor(gold);
    text.drawText(titleX,card.y+11.5f*s-text.lineHeight()/2.f,lesson.title,false);
    fill(renderer,ui.buttons[Close],pressed==Close ? mint : SDL_Color{45,60,82,255});
    label(ui.buttons[Close],"X",pressed==Close ? ink : paper,ui.font+1);

    float y=card.y+21*s;
    text.setColor(paper);
    text.setScale(ui.font);
    for (const auto& line : ui.lines) {
        text.drawText(x,y,line,false);
        y+=9*s;
    }
    const char* labels[]{"ZURUECK",stop==Ready ? "VON VORN" : paused ? "AUTO" : "PAUSE",
                         stop==Ready ? "FERTIG" : stop==Map ? "ZUM DORF" : "WEITER"};
    for (const auto action : {Back,Play,Next}) {
        const auto rect=ui.buttons[action];
        const bool disabled=stop==Map && action==Back;
        const auto bg=pressed==action ? mint : action==Next ? gold : SDL_Color{45,60,82,255};
        fill(renderer,rect,bg);
        const auto color=disabled ? SDL_Color{112,131,153,255} : action==Next || pressed==action ? ink : paper;
        label(rect,labels[action],color,ui.font);
    }
}
