#include "tutorial.h"
#include "engine/ui/display.h"
#include "game/i18n/language.h"
#include "game/view/upgrade_menu.h"
#include "game/view/world_renderer.h"
#include <limits>
#include <sstream>

namespace {
constexpr SDL_Color gold{255,201,88,255}, paper{255,244,218,255}, mint{119,228,190,255};
constexpr SDL_Color ink{22,28,47,255};
constexpr int partner=3; // Electric Bee, available for treaties in both modes.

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
    const auto& mill=VillageTrade::contracts[0];
    const auto price=std::to_string(VillageTrade::price(partner,0));
    lessons=std::to_array<Lesson>({
        {i18n::tr("Deine Karte"), world.singleMap ? i18n::tr("Tippe auf einen Ort, um ihn in deiner Welt anzusehen.") : i18n::tr("Klicke auf die Karte, um ein Gebiet zu betreten."),
         i18n::tr("Diese Tour zeigt ein Beispieldorf. Dein Spielstand bleibt unberuehrt.")},
        {i18n::tr("Fuenf Doerfer"), i18n::tr("Gruen zeigt deine Leute, Rot die Gegner und Gold anrueckende Angreifer."),
         i18n::tr("Klicke in der Uebersicht auf HEIMAT, um ins Dorf zu zoomen.")},
        {i18n::tr("Dein Rathaus"), i18n::format("Bewege die Kamera mit {0} und zoome mit dem Mausrad.",{cameraKeys}),
         i18n::tr("Die gruene Fahne bringt dich jederzeit zurueck zum Rathaus.")},
        {i18n::tr("Das Dorfmenue"), i18n::tr("Hier findest du Kaserne, Bau, Dorf und Handel."),
         world.singleMap ? i18n::format("UEBERSICHT zeigt alle Doerfer. Mit {0} oeffnest du die Karte.",{key(GameSettings::Map)}) :
         i18n::format("UEBERSICHT oder {0} zeigt alle fuenf Doerfer. KARTE bringt dich zurueck.",{key(GameSettings::Map)})},
        {i18n::tr("Der Blumenheld"), i18n::tr("Mit den Pfeiltasten laeufst du, mit der Leertaste springst du."),
         i18n::tr("Im Wasser schwimmst du. Nutze Treppen, um Hoehen zu wechseln.")},
        {i18n::tr("Truppen befehligen"), i18n::tr("Klicke auf eine Figur. Ist sie verdeckt, klicke auf das Auge."),
         i18n::tr("Ziehe einen Rahmen um mehrere. Ein Bodenklick bewegt die Gruppe mit den Ringen.")},
        {i18n::tr("Erz aus der Mine"), i18n::tr("Oben siehst du deinen Vorrat und darunter das Erz pro Sekunde."),
         i18n::tr("Davon bezahlst du Gebaeude, Verstaerkung und Ausbauten.")},
        {i18n::tr("Bis ins Erzlager"), i18n::tr("Neue Minen bekommen ein Gleis zum Lager und eine eigene Lore."),
         i18n::tr("An Weichen warten die Loren aufeinander. Dein Ertrag bleibt gleich.")},
        {i18n::tr("Gebaeude ausbauen"), i18n::tr("Am Lager findest du INFO und AUSBAU."),
         i18n::format("DORF oder {0} zeigt Leben und Stufen bis 20.",{key(GameSettings::Village)})},
        {i18n::tr("Die Kaserne"), i18n::format("Oeffne mit {0} die Kaserne. Waehle eine Figur und dann AUFWERTEN.",{key(GameSettings::Barracks)}),
         i18n::tr("Die ersten drei Stufen zeigen Schaeden. Auf Stufe 4 ist die Figur repariert. Danach verbesserst du ihre Ausruestung.")},
        {i18n::tr("Platz zum Bauen"), i18n::format("Oeffne BAUEN mit {0}. Waehle ein Gebaeude und dann einen freien Platz.",{key(GameSettings::Build)}),
         i18n::tr("WEIZENFELD saet und erntet automatisch. Die Aehre oben oeffnet den Handel mit Korn.")},
        {i18n::tr("Die Bauhuette"), i18n::tr("Mit der Huette kommen zwei Bauarbeiter ins Dorf."),
         i18n::tr("Waehle einen aus und schicke ihn wie eine Truppe zu seinem Einsatzort.")},
        {i18n::tr("Nachtschicht"), i18n::tr("Steht ein Baum im Weg, klicke mit dem Bauarbeiter auf den Stamm."),
         i18n::tr("Nachts leuchtet seine Lampe. Nach drei Hieben bekommst du Holz.")},
        {i18n::tr("Verteidigung"), i18n::tr("Tuerme feuern selbst. Schicke Verwundete zur Heilhuette hinter der Front."),
         i18n::tr("Waehle einen Bauarbeiter und klicke zur Reparatur auf Rathaus, Mauer oder Turm.")},
        {i18n::tr("Auf zur Muehle"), i18n::format("Die Muehle liefert {0} Korn fuer {1} Erz. {2} Erz bleiben in Reserve.",
            {std::to_string(mill.yield),std::to_string(mill.cost),std::to_string(VillageTrade::reserve)}),
         i18n::format("Oeffne HANDEL mit {0}. Waehle eine Route zum Folgen oder PAUSE zum Anhalten.",{key(GameSettings::Trade)})},
        {i18n::tr("Vom Hof zum Markt"), i18n::format("Waehle AUSBAU MARKT fuer {0} Korn und {1} Erz.",
            {std::to_string(mill.required),std::to_string(mill.ore)}),
         i18n::tr("Das Saegewerk tauscht Korn gegen Holz. Die Gilde schaltet die Schmiede frei.")},
        {i18n::tr("Handel mit Nachbarn"), i18n::tr("Oeffne unter HANDEL den Reiter DOERFER."),
         i18n::tr("Du kannst schon vom Hof aus Korn verkaufen. Pro Ware waehlst du ein Dorf.")},
        {i18n::tr("Frieden anbieten"), i18n::tr("Waehle FRIEDEN bei der Elektrobiene."),
         i18n::tr("Beide Rathaeuser muessen stehen. Warte, bis das Dorf nicht mehr angreift.")},
        {i18n::tr("Den Vertrag bestaetigen"), i18n::format("ZAHLEN sichert dir dauerhaften Frieden fuer {0} Erz.",{std::to_string(VillageTrade::treatyCost)}),
         i18n::tr("Im Storymodus verbuendest du dich mit Marschall und Brummfels im Lauf der Geschichte.")},
        {i18n::tr("Korn verkaufen"), i18n::tr("KORN ist gewaehlt. Druecke bei der Elektrobiene auf HANDELN."),
         i18n::format("Sie zahlt {0} Erz fuer {1} Korn. Die Preise unterscheiden sich je nach Dorf.",{price,std::to_string(VillageTrade::loads[0])})},
        {i18n::tr("Dem Haendler folgen"), i18n::tr("Waehle die Zeile der Elektrobiene, um dem Luftschiff zu folgen."),
         i18n::tr("STOPP beendet die Route nach dieser Fahrt.")},
        {i18n::tr("Erz auf dem Heimweg"), i18n::format("Erst bei der Rueckkehr erhaeltst du die {0} Erz.",{price}),
         i18n::tr("Bei DORF SPART ERZ wartet dein Haendler vor Ort auf die Zahlung.")},
        {i18n::tr("Angriff auf den Turm"), i18n::tr("Waehle deine Truppen und klicke den feindlichen Turm an."),
         i18n::tr("Steht jemand davor, gib den Angriffsbefehl per Rechtsklick.")},
        {i18n::tr("Der dunkle Marschall"), i18n::tr("Die violette Fahne fuehrt zum Marschall. Seine Kaserne ersetzt gefallene Wachen."),
         i18n::tr("Zerstoere sein Erzlager, um den Nachschub zu stoppen.")},
        {i18n::tr("Brummfels"), i18n::tr("Die orange Fahne fuehrt zu Brummfels. Geh auf Abstand, wenn er den Fuss hebt."),
         i18n::tr("Besiegte Anfuehrer kehren nicht zurueck.")},
        {i18n::tr("Die Elektrobiene"), i18n::tr("Das gelbe Symbol zeigt den Schwarm. Seine zehn Wachen kaempfen mit Strom."),
         i18n::tr("Die Biene kann aus der Luft angreifen.")},
        {i18n::tr("Die Dampflibelle"), i18n::tr("Das tuerkise Symbol zeigt das Dorf der Dampflibelle. Ihre Maschinen laufen mit Dampf."),
         i18n::tr("Auch hier bezahlt die Kaserne neue Wachen mit Erz.")},
        {i18n::tr("Die letzte Schlacht"), i18n::tr("Faellt dein Rathaus, entscheidet die Lage ueber das Schicksal des Helden."),
         world.singleMap ? i18n::tr("NEU BEGINNEN sichert den Spielstand und startet diese Welt neu.") :
         i18n::tr("NEU BEGINNEN sichert den alten Stand und startet nur dieses Gebiet neu.")},
        {i18n::tr("Der vierte Schlag"), i18n::tr("Im Dorfmenue schaltest du die Geschichte ein und aus."),
         i18n::tr("Folge dem Herz zum Rathaus. Antworte beim vierten Schlag mit Leertaste oder Tippen.")},
        {i18n::tr("Du bist bereit"), i18n::tr("FERTIG bringt dich zurueck. Waehle einen Ort auf der Karte."),
         i18n::tr("Mit DORFMENUE und KARTE kommst du zur Karte zurueck.")}
    });
    if (GameSettings::mobile) {
        if (!world.singleMap) lessons[Map].first=i18n::tr("Tippe auf die Karte, um ein Gebiet zu betreten.");
        lessons[Overview].second=i18n::tr("Tippe in der Uebersicht auf HEIMAT, um ins Dorf zu zoomen.");
        lessons[Home].first=i18n::tr("Ziehe die Karte mit einem Finger. Mit zwei Fingern zoomst du.");
        lessons[Menu].second=i18n::tr("UEBERSICHT zeigt alle Doerfer. KARTE bringt dich zurueck.");
        lessons[Hero].first=i18n::tr("Bewege den Helden mit dem Stick links. Tippe rechts auf SPRUNG.");
        lessons[Squad].first=i18n::tr("Tippe auf eine Figur oder auf ihr Auge, falls sie verdeckt ist.");
        lessons[Squad].second=i18n::tr("Mit GRUPPE ziehst du einen Rahmen oder tippst weitere Figuren an. Tippe auf den Boden zum Bewegen.");
        lessons[Depot].first=i18n::tr("Tippe auf ein Gebaeude, um es auszubauen.");
        lessons[Depot].second=i18n::tr("DORF zeigt Leben und Stufen bis 20.");
        lessons[Barracks].first=i18n::tr("Oeffne die KASERNE im Dorfmenue. Waehle eine Figur und dann AUFWERTEN.");
        lessons[Build].first=i18n::tr("Waehle BAUEN und ein Gebaeude. Tippe zweimal auf den Bauplatz.");
        lessons[Build].second=i18n::tr("WEIZENFELD erntet von selbst. Tippe auf die Aehre fuer den Kornhandel.");
        lessons[Wood].first=i18n::tr("Tippe mit einem Bauarbeiter auf den Stamm, um einen Baum zu faellen.");
        lessons[Defense].second=i18n::tr("Tippe mit einem Bauarbeiter auf ein beschaedigtes Gebaeude.");
        lessons[Trade].second=i18n::tr("Oeffne HANDEL im Dorfmenue. Tippe auf eine Route zum Folgen oder auf PAUSE.");
        lessons[Tower].first=i18n::tr("Tippe mit deinen Truppen auf den Turm. Ist er verdeckt, tippe erst auf BEFEHL.");
        lessons[Tower].second=i18n::tr("ABWAHL bricht den Angriff ab und waehlt wieder den Helden.");
        lessons[Story].second=i18n::tr("Folge dem Herz zum Rathaus. Tippe beim vierten Schlag.");
    }
    prepareWorksite();
    village.loadStoryArt();
    village.camera=start;
    const auto& selection=world.getSelection();
    if (selection.active) {
        mapPoint={selection.x+PIXEL_SIZE*.5f,selection.y+PIXEL_SIZE*.5f};
        return;
    }
    int w,h;
    Display::size(r,&w,&h);
    const auto p=start.screenToWorld(w/2,h/2);
    // Find a nearby land pixel without modifying the player's selection.
    float best=std::numeric_limits<float>::max();
    for (int y=PIXEL_SIZE/2;y<MAP_HEIGHT;y+=PIXEL_SIZE) for (int x=PIXEL_SIZE/2;x<MAP_WIDTH;x+=PIXEL_SIZE) {
        const float dx=static_cast<float>(x-p.x), dy=static_cast<float>(y-p.y);
        if (dx*dx+dy*dy<best && (!world.singleMap || WorldModel::tileAt({float(x),float(y)})) &&
            world.getWaterKindAt(float(x),float(y))==WorldModel::WaterKind::None) {
            best=dx*dx+dy*dy;
            mapPoint={static_cast<float>(x),static_cast<float>(y)};
        }
    }
}

Tutorial::Layout Tutorial::layout(int width, int height) const {
    const auto hud=VillagePanel::layout(width,height);
    const float top=stop==Map || stop==Overview ? 0.f : hud.menu().y+hud.menu().h+6;
    const int font=std::clamp(std::min(width/310,height/230),height>=360 ? 2 : 1,4);
    const float s=static_cast<float>(font);
    const float gap=3*s;
    const float w=std::min(width-2*gap,376*s);
    const float buttonH=std::max(32.f,16*s);
    Layout ui{};
    const Text text(font,paper,1,renderer,Text::Reading);
    for (const auto& sentence:{lessons[stop].first,lessons[stop].second}) {
        const auto lines=text.wrap(sentence,w-14*s);
        ui.lines.insert(ui.lines.end(),lines.begin(),lines.end());
    }
    const float h=buttonH+(33+11.f*ui.lines.size())*s;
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

void Tutorial::prepareWorksite() {
    // The unsaved village always uses the same seed. Set the example hut
    // on the clearing at the east treeline, away from the starting tracks.
    const auto home=village.houses[0];
    const SDL_FPoint hut{home.x+192,home.y-128};
    auto& site=village.bases.buildings.emplace_back(StrategyCampaign::BuilderHut,hut,false,0);
    village.registerBuilding(site);
    village.upgrades.addSite(site);
    // The woodland edge moves with the clearing. Test the actual axe approach
    // without starting the demonstration before the player reaches this lesson.
    auto& terrain=village.tileModel;
    const auto tile=TileModel::worldToTile(hut.x,hut.y);
    float best=std::numeric_limits<float>::max();
    for (int y=int(tile.y)-12;y<=int(tile.y)+12;++y) {
        for (int x=int(tile.x)-12;x<=int(tile.x)+12;++x) {
            const auto candidate=terrain.tree(y*TILE_SIZE+x);
            if (!candidate) continue;
            const float distance=std::hypot(candidate->foot.x-hut.x,candidate->foot.y-hut.y);
            if (distance>=best) continue;
            auto worker=village.builders.front();
            if (!worker.fell(candidate->id,terrain)) continue;
            best=distance;
            tree=candidate;
        }
    }
}

// Rebuild each demonstration from the same stock, including on Back and replay.
// Use the normal economy without enabling raids or saves in the example village.
void Tutorial::prepareTrade() {
    auto& supplies=village.supplies;
    auto& battle=village.skeleton;
    if (stop<Market || stop>Homecoming) {
        if (tradeStart) {
            supplies=std::move(tradeStart->original);
            battle=std::move(tradeStart->battle);
            tradeStart.reset();
        }
        return;
    }
    if (!tradeStart) {
        tradeStart.emplace(supplies,supplies,battle);
        // Wait for the grain merchant to fill the store and finish unloading.
        const auto& economy=supplies.economy();
        const auto& trade=economy.trade();
        for (int i=0;i<12;++i) {
            if (trade.full(0) && !trade.merchant(0).time &&
                economy.ore(0)>=VillageTrade::treatyCost+VillageTrade::contracts[0].ore) break;
            supplies.update(30,village.bases,battle);
        }
        tradeStart->stocked=supplies;
    } else {
        supplies=tradeStart->stocked;
        battle=tradeStart->battle;
    }

    auto& panel=village.panel;
    panel.trading=stop!=Homecoming;
    if (stop==Market) return;
    if (!supplies.upgradeMarket() || stop==Partners) return;
    panel.partnerGood=0;
    if (stop==Pay) panel.peaceConfirm=partner;
    if (stop<=Pay) return;
    if (!supplies.negotiate(partner,battle) || stop==Sale) return;
    const auto home=village.houses[0], buyer=village.houses[partner];
    if (!supplies.tradeWith(0,partner,battle) ||
        !supplies.dispatch(0,std::hypot(buyer.x-home.x,buyer.y-home.y),battle)) return;
    if (stop==Homecoming) {
        const auto& trip=supplies.economy().trade().shipment(0);
        supplies.advanceShipment(0,trip.duration,battle);
        supplies.advanceShipment(0,VillageTrade::exchange,battle);
    }
}

SDL_FRect Tutorial::tradeAction(const VillagePanel::Layout& hud) const {
    switch (stop) {
        case Market: return hud.upgrade();
        case Partners: return hud.tradeTab(3);
        case Peace: case Pay: case Sale: return hud.toggle(partner-1);
        case Shipment: {
            auto row=hud.route(partner-1);
            row.w=hud.toggle(partner-1).x-row.x-2*hud.tradeScale;
            return row;
        }
        default: return {};
    }
}

int Tutorial::panelHeight(const Layout& ui,int height) const {
    if (stop>=Market && stop<=Shipment) return std::max(100,int(ui.card.y)-8);
    return village.panel.menuOpen || stop==Build ? std::max(180,int(ui.card.y)-8) : height;
}

void Tutorial::go(Stop page) {
    if (stop==Wood && tree) {
        // Rewind the example even when the user jumps back mid-swing.
        village.dayCycle=daytime;
        village.builders.front()=VillageBuilder(VillageUpgrades::foundingSites,village.bases.buildings.back().foot,false);
        std::istringstream untouched;
        village.tileModel.readTrees(untouched);
        village.noticeTime=0;
        const auto p=village.projectFoot(tree->foot);
        village.tileRenderer.invalidateTree(p);
    }
    from=village.camera;
    if (page==Map) from=mapStart;
    else if (stop==Map) {
        int w,h;
        Display::size(renderer,&w,&h);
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
    village.hovered.reset();
    village.pointer={-1,-1};
    village.panel.close();
    village.panel.menuOpen=stop==Menu || stop==Story || stop==Ready;
    village.panel.building=stop==Build;
    prepareTrade();
    if (stop==Hut || stop==Wood) village.selected.insert(village.firstBuilder());
    if (stop==Wood && tree) {
        daytime=village.dayCycle;
        village.dayCycle.advance(DayCycle::period-village.dayCycle.secondsOfDay());
        village.builders.front().fell(tree->id,village.tileModel);
    }
    if (stop==Trade) {
        village.panel.trading=true;
        // Even when skipping straight here, show the first real trading trip.
        for (int i=0;i<20 && !village.supplies.economy().trade().merchant(0).away();++i)
            village.supplies.update(1,village.bases,village.skeleton);
    }
}

bool Tutorial::act(Action action) {
    if (action==Close || (action==Next && stop==Ready)) return true;
    if (action==Back && stop!=Map) go(static_cast<Stop>(stop-1));
    if (action==Next || action==TryTrade) go(static_cast<Stop>(stop+1));
    if (action==Play) {
        if (stop==Ready) {
            paused=false;
            go(Map);
        } else paused=!paused;
    }
    return false;
}

bool Tutorial::handleEvent(const SDL_Event& event) {
    int w,h;
    Display::size(renderer,&w,&h);
    controls.update(event,w,h);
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
    const auto ui=layout(w,h);
    const SDL_FPoint point=mouse ? SDL_FPoint{event.button.x,event.button.y}
                                 : SDL_FPoint{event.tfinger.x*w,event.tfinger.y*h};
    Action hit=None;
    for (auto action : {Back,Play,Next,Close})
        if (SDL_PointInRectFloat(&point,&ui.buttons[action])) hit=action;
    if (hit==None && stop>=Market && stop<=Shipment) {
        const auto target=tradeAction(VillagePanel::layout(w,panelHeight(ui,h)));
        if (SDL_PointInRectFloat(&point,&target)) hit=TryTrade;
    }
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
        // Keep the scenery alive without mixing mine deliveries into the sale.
        else if (tradeStart) village.advanceVillageClock(tick);
        else village.updateVillage(tick);
        if (stop==Shipment || stop==Homecoming) {
            // Compress the distance-dependent flight into the lesson, leaving
            // time to see the sale or the ore arriving at the town hall.
            const auto& trip=village.supplies.economy().trade().shipment(0);
            if (trip.away() && (stop==Homecoming || !trip.returning()))
                village.supplies.advanceShipment(0,tick*trip.duration/6.,village.skeleton);
        }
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
            const auto frame=around({foot.x,foot.y-32},60,80);
            bounds.y-=village.player->getJumpHeight();
            return {bounds,frame,{}};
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
        case Overview: {
            auto frame=around(home,180,210);
            for (const auto& building:village.bases.buildings) {
                auto bounds=around(village.projectFoot(building.foot),140,210);
                SDL_GetRectUnionFloat(&frame,&bounds,&frame);
            }
            return {{},frame,{}};
        }
        case Menu: return {{},overview,hud.overview()};
        case Story: return {{},overview,hud.chronicle()};
        case Ready: return {{},overview,hud.world()};
        case Build: return {{},overview,hud.option(3)};
        case Market: case Partners: case Peace: case Pay: case Sale: case Shipment:
            return {{},overview,tradeAction(hud)};
        case Homecoming: {
            const auto foot=village.projectFoot(village.traderFoot(0));
            return {{},around({foot.x,foot.y-65},210,170),hud.stock()};
        }
        case Wood:
            if (tree) {
                const auto foot=village.projectFoot(tree->foot);
                const auto worker=village.projectFoot(village.builders.front().position);
                const auto box=around({worker.x,worker.y-18},36,43);
                const float height=float(tree->height());
                const auto target=around({foot.x,foot.y-height/2},float(tree->size),height);
                SDL_FRect frame;
                SDL_GetRectUnionFloat(&box,&target,&frame);
                const bool done=village.tileModel.felled(tree->id);
                frame.y-=11;
                frame.h+=15;
                return {done ? SDL_FRect{} : target,frame,hud.selection()};
            }
            [[fallthrough]];
        case Home:
        case Defeat:
        case Mine:
        case Depot:
        case Defense:
        case Tower:
        case Barracks:
        case Hut: {
            C::Kind kind=C::Hall;
            auto tab=hud.village(0);
            if (stop==Mine) { kind=C::Mine; tab=hud.stock(); }
            if (stop==Depot) { kind=C::Depot; tab=hud.menu(); }
            if (stop==Barracks) { kind=C::Workshop; tab=hud.menu(); }
            if (stop==Hut || stop==Wood) { kind=C::BuilderHut; tab=hud.selection(); }
            if (stop==Defense) kind=C::Tower;
            if (stop==Tower) { kind=C::Tower; tab=hud.village(1); }
            for (const auto& building : village.bases.buildings) {
                if (building.base!=(stop==Tower ? 1 : 0) || building.kind!=kind) continue;
                const auto foot=village.projectFoot(building.foot);
                const auto box=village.campArt.spriteBounds(kind,building.enemy,foot,2);
                auto frame=box;
                if (kind==C::BuilderHut) frame.h+=30;
                if (stop==Depot) { frame.y-=30; frame.h+=30; }
                return {box,frame,tab};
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
        case Trade: {
            const auto& road=village.roads[0];
            if (road.path.points.empty()) break;
            const auto foot=village.projectFoot(road.at(economy.trade().merchant(0).distance()));
            const auto box=around({foot.x,foot.y-21},46,53);
            return fixed(box,hud.menu());
        }
        case Marshal:
        case Golem:
        case Bee:
        case Dragonfly:
            for (const auto& foe : village.skeleton.fighters()) {
                if (!foe.isLeader() || foe.base!=1+stop-Marshal) continue;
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
    Display::size(renderer,&w,&h);
    if (w<=0 || h<=0) return;
    const auto ui=layout(w,h);
    const int panelH=panelHeight(ui,h);
    auto target=focus(VillagePanel::layout(w,panelH));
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
        if (stop==Overview) {
            if (t>.65f) village.drawOverviewPins(w,h);
        } else {
            // Show the merchant's route without covering him with the ledger.
            const VillagePanel collapsed;
            const auto& panel=stop==Trade ? collapsed : village.panel;
            panel.render(renderer,village.campArt,village.supplies,village.actionIcons.get(),
                         village.selected.size(),w,panelH,{},&village.traders,false,nullptr,nullptr,nullptr,
                         tradeStart ? &village.skeleton : nullptr);
            if (panel.menuOpen && village.storyFrame) village.drawStory(w,panelH);
        }
    }

    // First show the building. Then demonstrate where to buy the next level
    // using the live roster, prices and health bars. Keep the building in
    // view on short screens where the upgrade rows would be illegible.
    if ((stop==Depot || stop==Barracks) && elapsed>=duration/2) {
        using U=VillageUpgrades;
        const U::Target upgrade=stop==Depot ? U::Target{U::Village,StrategyCampaign::Depot} : U::Target{U::Squad,0};
        UpgradeMenu menu(w,h,village.upgrades.count(upgrade.tab));
        menu.s=std::min(menu.s,(ui.card.y-menu.y-10)/menu.totalHeight());
        if (menu.s>=.6f) {
            menu.draw(renderer,village.upgrades,upgrade,village.supplies.economy(),
                      village.campArt,village.friendArt,village.traders,village.mineCart);
            target.subject={};
            target.tab=menu.buy();
        }
    }

    if (stop==Depot && t==1 && target.subject.w>0) {
        const auto p=center(target.subject);
        village.pointer={p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
        village.drawBuildingHover(w,h);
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
        brackets(renderer,{box.x-gap,box.y-gap,box.w+2*gap,box.h+2*gap},thickness);
        if (pointer && stop!=Depot && stop!=Hero && stop!=Squad) {
            const float scale=std::min(thickness,std::floor((box.y-gap-ui.top)/15));
            if (scale>=1)
                FigureAnimations::drawCell(renderer,pointer.get(),int(elapsed/.14)%6,6,16,16,{8,15},
                    {std::round(box.x+box.w/2),std::round(box.y-gap)},scale,SDL_FLIP_NONE);
        }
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

    Text text(ui.font,gold,1,renderer,Text::Reading);
    const auto button=[&](Action action,const char* value,int size) {
        const auto rect=ui.buttons[action];
        const auto state=controls.state(rect,action==Next,stop!=Map || action!=Back);
        ButtonSkin::draw(renderer,rect,state);
        ButtonSkin::label(renderer,rect,value,state,size);
    };
    const auto number=std::to_string(stop+1)+"/"+std::to_string(std::size(lessons));
    text.setColor(mint);
    text.drawText(x,card.y+8*s,number,false);
    const auto titleX=x+text.measureTextWidth(number)+7*s;
    const std::string title=stop==Wood && village.noticeTime>0 ? village.repairNotice : lesson.title;
    Text heading(ui.font+1,gold,1,renderer);
    heading.fitLabel(title,ui.buttons[Close].x-titleX-6,15*s,ui.font+1);
    heading.drawText(titleX,card.y+11.5f*s-heading.labelHeight(title)/2.f,title,false);
    button(Close,"X",ui.font+1);

    float y=card.y+21*s;
    text.setColor(paper);
    for (const auto& line : ui.lines) {
        text.drawText(x,y,line,false);
        y+=11*s;
    }
    const char* labels[]{i18n::tr("ZURUECK"),stop==Ready ? i18n::tr("VON VORN") : paused ? i18n::tr("AUTO") : i18n::tr("PAUSE"),
                         stop==Ready ? i18n::tr("FERTIG") : stop==Map ? i18n::tr("ZUM GEBIET") : i18n::tr("WEITER")};
    for (const auto action : {Back,Play,Next}) button(action,labels[action],ui.font);
}
