#include "upgrade_menu.h"

void UpgradeMenu::draw(SDL_Renderer* renderer, const U& levels, U::Target focus, int ore,
                       const StrategySprites::Atlas& atlas, const FigureAnimations::LevelSheets& friends,
                       const FigureAnimations::LevelSheets& traders, const MineRail::CartSheets& carts) const {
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
        text.setScale(size);
        while (size>1 && (text.measureTextWidth(value)>box.w-3 || text.lineHeight()>box.h-1)) text.setScale(--size);
        text.setColor(color);
        text.drawText(box.x+(left?0:(box.w-text.measureTextWidth(value))/2),
                      box.y+(box.h-text.lineHeight())/2,value,false);
    };
    fill(bounds(),ink);
    constexpr std::array tabs{"TRUPPEN","DORF","HANDEL"};
    for (int i=0;i<3;++i) {
        const auto box=tab(i);
        fill(box,focus.tab==i?moss:navy);
        if (focus.tab==i) fill({box.x,box.y+box.h-2*s,box.w,2*s},mint);
        label(box,tabs[i],paper);
    }
    const auto portrait=[&](U::Target t,int rank,SDL_FPoint foot,float scale) {
        const int i=t.slot;
        if (t.tab==U::Trade) {
            if (i%2==0) atlas.drawPost(renderer,i/2,rank,foot,scale*1.22f);
            else if (auto* art=traders.get(renderer,rank))
                FigureAnimations::drawCell(renderer,art,12*(i/2)+8,12,32,32,{16,30},foot,scale*1.22f,SDL_FLIP_NONE);
        } else if (t.tab==U::Squad && (!i || !StrategyCampaign::flying(VillageRoster::home[i-1].kind))) {
            if (auto* art=friends.get(renderer,rank))
                SpriteSequence::draw(renderer,art,0,i,foot,scale*(i?1.0f:1.13f),SDL_FLIP_HORIZONTAL);
        } else {
            StrategyCampaign::Entity sprite;
            sprite.kind=t.tab==U::Village?levels.kind(i):VillageRoster::home[i-1].kind;
            const auto shape=atlas.spriteBounds(sprite.kind,false,{},1);
            const float size=37*scale/std::max(shape.w,shape.h);
            StrategySprites::UnitMotion appearance;
            appearance.level=rank;
            appearance.clip=StrategyCampaign::flying(sprite.kind)?StrategySprites::UnitClip::Walk:StrategySprites::UnitClip::Idle;
            atlas.draw(renderer,sprite,foot,size,{255,255,255,255},appearance);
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
        fill(box,current?moss:navy);
        if (current) fill({box.x,box.y,3*s,box.h},amber);
        portrait(t,rank,{box.x+23*s,box.y+38*s},s);
        const float tx=box.x+46*s;
        label({tx,box.y+3*s,123*s,18*s},levels.name(t),current?amber:paper,true);
        const auto status=levels.blocked(t);
        const int limit=U::maximum(t);
        if (limit>3) {
            label({tx,box.y+21*s,42*s,18*s},std::to_string(rank)+"/"+std::to_string(limit),rank==limit?amber:mint,true);
        } else for (int j=0;j<3;++j) {
            const auto color=j<rank?(rank==limit?amber:mint):slate;
            fill({tx+j*14*s,box.y+27*s,11*s,6*s},color);
        }
        const auto cost=levels.price(t);
        const auto value=rank==limit?"MAX":status.empty()?std::to_string(cost)+" ERZ":"GESPERRT";
        label({tx+44*s,box.y+21*s,76*s,18*s},value,rank==limit?amber:status.empty() && ore>=cost?mint:muted);
    }
    if (pages>1) {
        for (int i=0;i<2;++i) {
            fill(arrow(i),navy);
            label(arrow(i),i?">":"<",paper);
        }
        label(rect(70,36+rows*45.f,210,30),std::to_string(page+1)+" / "+std::to_string(pages),muted);
    }
    const float top=totalHeight()-91;
    const auto rank=levels.level(focus);
    const int limit=U::maximum(focus);
    const int first=std::clamp(rank-1,1,limit-2);
    for (int stage=first;stage<first+3;++stage) {
        const float left=3+(stage-first)*115.f;
        const auto box=rect(left,top-55,113,53);
        fill(box,stage==rank?moss:navy);
        label(rect(left+5,top-54,28,51),std::to_string(stage),stage==rank?amber:muted);
        if (focus.tab==U::Village && levels.kind(focus.slot)==StrategyCampaign::Mine) {
            portrait(focus,stage,{box.x+55*s,box.y+47*s},s*1.22f);
            // Loaded broadside view with the same wheelbase and gauge as the track.
            constexpr MineRail::CartPose loaded{{},0,96,{128,128},{{{-6,-3},{-6,3},{6,-3},{6,3}}}};
            loaded.draw(renderer,carts.get(renderer,stage),{s*1.24f,box.x+94*s,box.y+41*s});
        } else portrait(focus,stage,{box.x+64*s,box.y+47*s},s*1.26f);
    }
    label(rect(4,top+3,342,21),levels.name(focus)+"   STUFE "+std::to_string(rank)+"/"+std::to_string(limit),amber);
    label(rect(4,top+24,342,22),levels.effect(focus),paper);
    const auto status=levels.blocked(focus);
    const int cost=levels.price(focus);
    const bool ready=status.empty() && ore>=cost;
    const auto button=buy();
    fill(button,ready?moss:navy);
    const SDL_Color accent=rank==limit?amber:ready?mint:muted;
    fill({button.x,button.y+button.h-2*s,button.w,2*s},accent);
    const auto action=!status.empty()?status:ready?
        "AUFWERTEN   "+std::to_string(cost)+" ERZ":"NOCH "+std::to_string(cost-ore)+" ERZ";
    label(button,action,ready?paper:accent);
}
