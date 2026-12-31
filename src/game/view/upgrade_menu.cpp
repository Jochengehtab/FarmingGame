#include "upgrade_menu.h"
#include "game/i18n/language.h"

void UpgradeMenu::draw(SDL_Renderer* renderer, const U& levels, U::Target focus, const VillageEconomy& economy,
                       const StrategySprites::Atlas& atlas, const FigureAnimations::LevelSheets& friends,
                       const FigureAnimations::LevelSheets& traders, const MineRail::CartSheets& carts,
                       const ButtonSkin::Pointer& buttons, SDL_Texture* parts) const {
    constexpr SDL_Color paper{250,238,208,255}, muted{170,184,199,255}, amber{255,202,99,255};
    constexpr SDL_Color ink{14,19,34,255}, navy{28,36,55,255}, moss{31,77,73,255};
    constexpr SDL_Color mint{107,227,178,255}, slate{66,83,101,255};
    const auto fill=[&](SDL_FRect box,SDL_Color color) {
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_RenderFillRect(renderer,&box);
    };
    Text text(2,paper,1,renderer);
    const auto label=[&](SDL_FRect box,const std::string& value,SDL_Color color,bool left=false) {
        int size=std::max(2,static_cast<int>(2*s+0.25f));
        text.fitLabel(value,box.w-3,box.h-1,size);
        text.setColor(color);
        text.drawText(box.x+(left?0:(box.w-text.measureTextWidth(value))/2),
                      box.y+(box.h-text.labelHeight(value))/2,value,false);
    };
    fill(bounds(),ink);
    const auto ore=economy.ore(0);
    constexpr std::array tabs{"KASERNE","DORF","HANDEL"};
    const auto button=[&](SDL_FRect box,const std::string& value,bool selected=false,bool enabled=true) {
        const auto state=buttons.state(box,selected,enabled);
        ButtonSkin::draw(renderer,box,state,s);
        ButtonSkin::label(renderer,box,value,state,std::max(2,int(2*s+.25f)));
    };
    button(close(),"X");
    for (int i=0;i<3;++i) {
        button(tab(i),i18n::tr(tabs[i]),focus.tab==i);
    }
    const auto portrait=[&](U::Target t,int rank,SDL_FPoint center,bool preview=false) {
        const int i=t.slot;
        const float scale=preview ? 1.26f*s : s;
        SDL_FPoint foot{center.x,center.y+(preview?20.5f:17.f)*s};
        // Fit both dimensions. The wall and trade posts extend below their ground anchor.
        const auto fit=[&](SDL_FRect bounds,bool withCart=false) {
            const float width=preview ? (withCart?48:78)*widthScale : 40*s;
            const float height=(preview?previewHeight-6:42)*s;
            const float zoom=std::min(width/bounds.w,height/bounds.h);
            foot.y=center.y-(bounds.y+bounds.h/2)*zoom;
            return zoom;
        };
        if (t.tab==U::Trade) {
            if (i%2==0) {
                const float zoom=fit({-16,-30,32,32});
                atlas.drawPost(renderer,i/2,rank,foot,zoom);
            } else if (auto* art=traders.get(renderer,rank))
                FigureAnimations::drawCell(renderer,art,12*(i/2)+8,12,50,50,{25,47},foot,scale*1.22f*32/50,SDL_FLIP_NONE);
        } else if (t.tab==U::Squad && (!i || !StrategyCampaign::flying(VillageRoster::home[i-1].kind))) {
            if (auto* art=friends.get(renderer,rank))
                SpriteSequence::draw(renderer,art,SpriteSequence::friendPose(0,i),foot,scale*(i?1/1.14f:1.13f/1.4f),SDL_FLIP_HORIZONTAL);
        } else {
            StrategyCampaign::Entity sprite;
            sprite.kind=t.tab==U::Village?levels.kind(i):VillageRoster::home[i-1].kind;
            const auto shape=atlas.spriteBounds(sprite.kind,false,{},1);
            const float size=t.tab==U::Village ? fit(shape,sprite.kind==StrategyCampaign::Mine)
                                               : 37*scale/std::max(shape.w,shape.h);
            StrategySprites::UnitMotion appearance;
            appearance.level=rank;
            appearance.clip=StrategyCampaign::flying(sprite.kind)?StrategySprites::UnitClip::Walk:StrategySprites::UnitClip::Idle;
            // The hut's separate smoke plume reaches above its sprite.
            const bool hut=sprite.kind==StrategyCampaign::BuilderHut;
            SDL_Rect previous{};
            const bool clipped=hut && SDL_RenderClipEnabled(renderer);
            if (hut) {
                const float half=(preview?previewHeight:52)*s/2;
                SDL_Rect clip{int(center.x-45*s),int(center.y-half),int(90*s),int(2*half)};
                if (clipped) {
                    SDL_GetRenderClipRect(renderer,&previous);
                    SDL_GetRectIntersection(&previous,&clip,&clip);
                }
                SDL_SetRenderClipRect(renderer,&clip);
            }
            atlas.draw(renderer,sprite,foot,size,{255,255,255,255},appearance);
            if (hut) SDL_SetRenderClipRect(renderer,clipped?&previous:nullptr);
        }
    };
    const int page=focus.slot/pageSize;
    for (int n=0;n<pageSize;++n) {
        const int i=page*pageSize+n;
        if (i>=levels.count(focus.tab)) break;
        const U::Target t{focus.tab,i};
        const bool current=t==focus;
        const int rank=levels.level(t);
        const auto box=item(n);
        ButtonSkin::draw(renderer,box,buttons.state(box,current),s);
        portrait(t,rank,{box.x+23*s,box.y+26*s});
        const float tx=box.x+46*s;
        label({tx,box.y+4*s,box.w-52*s,15*s},levels.name(t),current?amber:paper,true);
        if (t.tab==U::Squad && economy.unfinished(i)) {
            const int built=economy.fitted(i);
            label({tx,box.y+19*s,box.w-52*s,14*s},i18n::format("BAUTEILE   {0}/3",{std::to_string(built)}),mint,true);
            label({tx,box.y+33*s,box.w-52*s,14*s},std::to_string(economy.partCost(i,built))+i18n::tr(" ERZ"),
                  economy.canFit(i)?amber:muted,true);
            continue;
        }
        if (t.tab==U::Village && i==StrategyCampaign::Mine && economy.needsShaft()) {
            label({tx,box.y+21*s,box.w-52*s,20*s},i18n::tr("BAUEN   0 ERZ"),mint,true);
            continue;
        }
        const auto [hp,capacity]=levels.health(t);
        const bool fallen=t.tab==U::Squad && hp<=0;
        const int limit=U::maximum(t);
        const auto cost=fallen?economy.recruitPrice(0,VillageRoster::recruitKind(i)):levels.price(t);
        const bool canReplace=fallen && economy.canRecruit(0,VillageRoster::recruitKind(i));
        const float space=box.w-96*s;
        if (capacity>0) {
            const SDL_Color life=hp*3<capacity?SDL_Color{255,142,107,255}:mint;
            fill({tx,box.y+22*s,37*s,5*s},slate);
            fill({tx,box.y+22*s,37*s*std::clamp(hp,0,capacity)/capacity,5*s},life);
            const auto health=std::to_string(hp)+"/"+std::to_string(capacity)+i18n::tr(" LP");
            label({tx+44*s,box.y+18*s,space,15*s},fallen?i18n::tr("GEFALLEN"):health,life,true);
        }
        const float line=box.y+(capacity?32.5f:24.f)*s;
        const float priceHeight=13*s+1;
        label({tx,line,42*s,priceHeight},std::to_string(rank)+"/"+std::to_string(limit),rank==limit?amber:muted,true);
        const bool locked=!levels.blocked(t).empty();
        const auto value=fallen?i18n::tr("ERSATZ"):rank==limit?i18n::tr("MAX"):locked?i18n::tr("GESPERRT"):std::to_string(cost)+i18n::tr(" ERZ");
        const bool ready=fallen?canReplace:!locked && ore>=cost;
        label({tx+44*s,line,space,priceHeight},value,canReplace?amber:ready?mint:muted,true);
    }
    if (pages>1) {
        for (int i=0;i<2;++i) {
            button(arrow(i),i?">":"<");
        }
        label(rect(70,36+rows*row,210,30),std::to_string(page+1)+" / "+std::to_string(pages),muted);
    }
    const float top=totalHeight()-91;
    if (focus.tab==U::Squad && economy.unfinished(focus.slot)) {
        const int built=economy.fitted(focus.slot);
        const int cost=economy.partCost(focus.slot,built);
        constexpr std::array names{"RUMPF","SPITZHACKE","SCHWERT","SCHILD","FUNKENSTAB","HERZ"};
        const auto component=[&](int i){return i==0 ? 0 : i==1 ? focus.slot : 5;};
        for (int i=0;i<VillageEconomy::partCount;++i) {
            const auto card=rect(3+115.f*i,top-2-previewHeight,113,previewHeight);
            fill(card,i<built?moss:i==built?slate:navy);
            const float size=std::min(card.w,card.h-16*s);
            const SDL_FRect image{card.x+(card.w-size)/2,card.y,size,size};
            const SDL_FRect src{32.f*component(i),0,32,32};
            if (parts) SDL_RenderTexture(renderer,parts,&src,&image);
            const auto price=std::to_string(economy.partCost(focus.slot,i))+i18n::tr(" ERZ");
            label({card.x,card.y+card.h-16*s,card.w,15*s},i<built?i18n::tr("MONTIERT"):price,i==built?amber:mint);
        }
        label(rect(4,top+3,342,20),levels.name(focus)+"   /   "+
              i18n::format("BAUTEILE   {0}/3",{std::to_string(built)}),amber);
        const bool site=economy.needsShaft();
        const bool laying=economy.trackProgress(0)<1 && economy.firstCompanionPending();
        const bool ready=economy.canFit(focus.slot);
        const auto part=i18n::tr(names[component(built)]);
        auto hint=site?i18n::tr("BAUE ZUERST DIE MINE"):laying?i18n::tr("DAS GLEIS ENTSTEHT"):
            i18n::format("ALS NAECHSTES   /   {0}",{part});
        if (ready && economy.firstCompanionPending()) {
            constexpr std::array thoughts{"ENDLICH GENUG ERZ FUER DEN RUMPF.","ICH ZEICHNE MEINE HAND AB.","OB DAS HERZ MICH HOEREN KANN?"};
            hint=i18n::tr(thoughts[built]);
        } else if (ready && built==1) {
            const int hero=levels.level({U::Squad,0});
            hint=i18n::tr(hero==1?"WIEDER KLEMMT DER KLEINE FINGER.":
                          hero<FigureLevels::repaired?"ICH UEBE AN MEINER EIGENEN HAND.":"WIR UEBEN AUCH DAS LOSLASSEN.");
        }
        label(rect(4,top+24,342,20),hint,paper);
        const auto action=site?i18n::tr("ZUR MINE"):ready?
            i18n::format("{0} EINBAUEN   {1} ERZ",{part,std::to_string(cost)}):
            ore<cost?i18n::tr("NOCH ")+std::to_string(cost-ore)+i18n::tr(" ERZ"):i18n::tr("MONTAGE GESPERRT");
        button(buy(),action,site || ready,site || ready);
        return;
    }
    const auto rank=levels.level(focus);
    const int limit=U::maximum(focus);
    const int first=std::clamp(rank-1,1,std::max(rank,levels.available(focus))-2);
    for (int stage=first;stage<first+3;++stage) {
        const float left=3+(stage-first)*115.f;
        const auto box=rect(left,top-2-previewHeight,113,previewHeight);
        fill(box,stage==rank?moss:navy);
        label(rect(left+3,top-2-previewHeight,24,previewHeight),std::to_string(stage),stage==rank?amber:muted);
        const float centerY=box.y+box.h/2;
        if (focus.tab==U::Village && levels.kind(focus.slot)==StrategyCampaign::Mine) {
            portrait(focus,stage,{box.x+52*widthScale,centerY},true);
            // Loaded broadside view with the same wheelbase and gauge as the track.
            constexpr MineRail::CartPose loaded{{},0,96,{128,128},{{{-6,-3},{-6,3},{6,-3},{6,3}}}};
            loaded.draw(renderer,carts.get(renderer,stage),{s*1.24f,box.x+94*widthScale,centerY+14*s});
        } else portrait(focus,stage,{box.x+69*widthScale,centerY},true);
    }
    if (focus.tab==U::Village && focus.slot==StrategyCampaign::Mine && economy.needsShaft()) {
        label(rect(4,top+2,342,21),i18n::tr("ALVA   /   DER ALTE SCHACHT"),amber);
        label(rect(4,top+24,342,20),i18n::tr("WIR GEBEN DIR HOLZ. DAS ERZ IST DEINS."),paper);
        button(buy(),i18n::tr("MINE AUFBAUEN   0 ERZ"),true);
        return;
    }
    const auto [hp,capacity]=levels.health(focus);
    const auto health=capacity?"   "+std::to_string(hp)+"/"+std::to_string(capacity)+i18n::tr(" LP"):"";
    label(rect(4,top+3,342,21),levels.name(focus)+i18n::tr("   STUFE ")+std::to_string(rank)+"/"+std::to_string(limit)+health,amber);
    const bool hut=focus.tab==U::Village && levels.kind(focus.slot)==StrategyCampaign::BuilderHut;
    const bool damaged=focus.tab==U::Village && hp<capacity;
    const bool figure=limit==FigureLevels::maximum;
    if (hut || damaged || figure) {
        const char* hint=hut ? "ARBEITER ANKLICKEN, DANN ZIEL" : damaged ? "BAUARBEITER ZUM REPARIEREN SCHICKEN" :
            rank==1 ? "SCHWER BESCHAEDIGT" : rank==2 ? "NOTDUERFTIG REPARIERT" :
            rank==3 ? "FAST WIEDERHERGESTELLT" : rank==FigureLevels::repaired ? "VOLLSTAENDIG REPARIERT" :
            rank==5 ? "VERBESSERTE AUSRUESTUNG" : "VOLLE AUSRUESTUNG";
        label(rect(4,top+21,342,14),i18n::tr(hint),mint);
        label(rect(4,top+35,342,14),levels.effect(focus),paper);
    } else label(rect(4,top+24,342,22),levels.effect(focus),paper);
    const bool fallen=focus.tab==U::Squad && hp<=0;
    const auto status=fallen?std::string{}:levels.blocked(focus);
    const int cost=fallen?economy.recruitPrice(0,VillageRoster::recruitKind(focus.slot)):levels.price(focus);
    const bool ready=fallen?economy.canRecruit(0,VillageRoster::recruitKind(focus.slot)):status.empty() && ore>=cost;
    const auto action=!status.empty()?status:ready?
        (!fallen?i18n::tr("AUFWERTEN   "):focus.slot?i18n::tr("ERSETZEN   "):i18n::tr("ZURUECKHOLEN   "))+std::to_string(cost)+i18n::tr(" ERZ"):
        ore<cost?i18n::tr("NOCH ")+std::to_string(cost-ore)+i18n::tr(" ERZ"):i18n::tr("ERSATZ GESPERRT");
    button(buy(),action,ready,ready);
}
