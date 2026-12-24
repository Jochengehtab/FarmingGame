#include "strategy_atlas.h"
#include "strategy_sprites.h"
#include "engine/view/swim_sprites.h"

namespace StrategySprites {

static SDL_Texture* bake(SDL_Renderer* renderer, const Sprite& sprite, std::span<const Accent> details, bool enemy) {
    auto* surface = SDL_CreateSurface(sprite.width * 2, sprite.height * 2, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return nullptr;
    SDL_ClearSurface(surface,0,0,0,0);
    const auto packedColor = [&](char value) {
        const auto c = color(value,enemy);
        return SDL_MapSurfaceRGBA(surface,c.r,c.g,c.b,c.a);
    };
    for (int y = 0; y < sprite.height; ++y) {
        const auto row = sprite.rows[y];
        for (std::size_t x = 0; x < row.size(); ++x) {
            if (row[x] == '.') continue;
            const SDL_Rect point{static_cast<int>(x)*2,y*2,2,2};
            SDL_FillSurfaceRect(surface,&point,packedColor(row[x]));
        }
    }
    for (const auto& detail : details) {
        const auto row = sprite.rows[detail.y];
        const auto packed = packedColor(detail.color);
        for (int x = detail.x; x < detail.x + detail.length && x < static_cast<int>(row.size()); ++x) {
            if (row[x] == '.') continue;
            for (int quarter = 0; quarter < 4; ++quarter) {
                if (!(detail.quarters & (1u << quarter))) continue;
                const SDL_Rect point{x*2+quarter%2,detail.y*2+quarter/2,1,1};
                SDL_FillSurfaceRect(surface,&point,packed);
            }
        }
    }
    auto* texture = SDL_CreateTextureFromSurface(renderer,surface);
    SDL_DestroySurface(surface);
    if (texture) {
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
    }
    return texture;
}

static SDL_Texture* loadCracks(SDL_Renderer* renderer, const char* name) {
    const auto path = getAssetPath(name);
    auto* texture = IMG_LoadTexture(renderer, path.c_str());
    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    }
    return texture;
}

static Uint8 corruptionAlpha() {
    // The ink-black fractures fade in briefly, then retreat into the blossom.
    const float phase = static_cast<float>(SDL_GetTicks() % 2800);
    return static_cast<Uint8>(255.0f * std::clamp(1.0f - std::abs(phase - 1400.0f) / 650.0f, 0.0f, 1.0f));
}

static int attackArtwork(const UnitMotion& motion) {
    return motion.attackSeed ? static_cast<int>((motion.attackSeed-1)%3) : std::clamp(motion.attackVariant,0,2);
}

// Combat phase 0.5 is the hit. Preserve the relative frame times on either side of it.
static float hitPhase(float phase, float contact) {
    return phase < 0.5f ? 2*phase*contact : std::lerp(contact,1.0f,2*phase-1);
}

static float hitPhase(float phase, const RosterSprites::Clip& clip, int frame) {
    const auto middle = (clip.ends[frame-1]+clip.ends[frame])*0.5f;
    return hitPhase(phase,middle/clip.duration());
}

static float campPhase(float phase, int column, int variant) {
    using namespace RosterSprites;
    // The five view angles of each move share a timeline.
    static constexpr std::array sheets{&RosterSprites::worker,&RosterSprites::blade,&RosterSprites::shield,
        &RosterSprites::spark,&RosterSprites::guard,&RosterSprites::archer,&RosterSprites::enemy_worker,&RosterSprites::marshal};
    static constexpr int contacts[][3]{
        {9,8,13}, {7,7,10}, {7,8,10}, {9,11,9}, {7,10,9}, {8,9,14}, {7,10,12}, {10,10,12}
    };
    if (variant>=3) return hitPhase(phase,eclipse.clips[variant-3],variant==3?23:27);
    return hitPhase(phase,sheets[column]->clips[5+variant],contacts[column][variant]);
}

struct Strike {
    int frame;
    int shot = -1;
    SDL_FPoint point{}; // Tip at impact in untrimmed sheet coordinates.
    bool beam = false;
    float releaseY = 34;
    bool ground = false;
};

static Strike groveStrike(std::size_t look, int variant) {
    using namespace RosterSprites;
    // Same order as TroopLook. Charges carry the actor to the target instead of releasing a shot.
    static constexpr Strike attacks[][3]{
        {{10,strohwickShots,{81,42}},{10,strohwickShots+1,{105,28}},{12,strohwickShots+2,{104,45},true,48,true}},
        {{9,kurbioShots,{102,40},true,37},{12,kurbioShots+1,{103,28}},{10,kurbioShots+2,{101,41}}},
        {{8,-1,{98,44}},{7,-1,{104,38}},{10,knolleShots,{91,36}}},
        {{9,-1,{99,37}},{12,maisglutShots,{100,24}},{11,maisglutShots+1,{101,23}}},
        {{9,floraquellShots,{98,38}},{9,floraquellShots+1,{88,25}},{10,floraquellShots+2,{107,35},true,32}},
        {{9,kesselschneckeShots,{101,42},true,42},{9,-1,{96,42}},{9,kesselschneckeShots+1,{98,52}}},
        {{11,windlaeuferShots,{99,36}},{9,windlaeuferShots+1,{92,38}},{8,windlaeuferShots+2,{107,38},true,38}},
        {{10,hammerschmiedinShots,{88,47},true,46,true},{7,hammerschmiedinShots+1,{68,35}},{8,hammerschmiedinShots+2,{105,25}}},
        {{10,uhrwerkkauzShots,{97,19}},{8,uhrwerkkauzShots+1,{82,29}},{11,uhrwerkkauzShots+2,{105,29}}},
        {{12,magnetkrabbeShots,{108,35},true,35},{7,magnetkrabbeShots+1,{105,37},true,37},{5,magnetkrabbeShots+2,{102,46}}},
        {{11,mooshirschShots,{92,28}},{8,mooshirschShots+1,{67,17}},{10,mooshirschShots+2,{105,52},true,51,true}},
        {{10,fuchsShots,{99,35}},{12,fuchsShots+1,{94,37}},{10,fuchsShots+2,{98,45}}},
        {{10,eichelShots,{104,43},true,43},{10,eichelShots+1,{106,51},true,51,true},{10,eichelShots+2,{104,46}}},
        {{10,giftfroschShots,{100,34}},{8,giftfroschShots+1,{104,38},true,39},{12,giftfroschShots+2,{104,53}}},
        {{10,pilzqualleShots,{94,13}},{8,pilzqualleShots+1,{101,34},true,42},{12,pilzqualleShots+2,{97,32}}},
        {{10,mondweberinShots,{93,25}},{9,mondweberinShots+1,{103,26},true},{10,mondweberinShots+2,{94,34}}},
        {{13,postkoiShots,{96,33}},{10,-1,{89,24}},{12,postkoiShots+1,{96,32}}},
        {{9,riffwartShots,{108,27},true,22},{10,-1,{88,49}},{10,riffwartShots+1,{84,46}}},
        {{10,funkohrShots,{90,33}},{12,funkohrShots+1,{76,41}},{8,funkohrShots+2,{99,13}}},
        {{6,sturmrochenShots,{105,33},true},{12,sturmrochenShots+1,{96,31}},{10,sturmrochenShots+2,{96,24}}}
    };
    static_assert(std::size(attacks)==static_cast<int>(TroopLook::Brummfels)-1);
    return attacks[look-1][variant];
}

void Atlas::drawShot(SDL_Renderer* renderer, RosterSprites::Pose pose, SDL_FPoint anchor, SDL_FPoint origin,
                     SDL_FPoint contact, float scale, const UnitMotion& motion, bool beam) const {
    if (!shots) shots.reset(FigureAnimations::load(renderer,RosterSprites::volley.path));
    if (!shots || scale<=0) return;
    const auto& clip = RosterSprites::volley.clips.at(pose.index);
    const int frame = clip.frame(pose.phase);
    const bool mirror = (motion.heading.x<0) != (contact.x<0);
    const auto flip = mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
    const SDL_FPoint pivot{static_cast<float>(clip.pivotX),static_cast<float>(clip.pivotY)};
    if (!motion.attackTarget || contact.x==0) {
        FigureAnimations::drawCell(renderer,shots.get(),frame,clip.columns,clip.width,clip.height,pivot,
                                    motion.attackTarget.value_or(anchor),scale,flip,{255,255,255,255},clip.top);
        return;
    }

    // Orient the effect about its muzzle. Extend continuous beams, but translate loose projectiles
    // along the authored path so a long shot doesn't stretch a round fireball into an oval.
    const float sign = mirror ? -1.0f : 1.0f;
    const SDL_FPoint from{anchor.x+sign*origin.x*scale,anchor.y+origin.y*scale};
    const SDL_FPoint aim{motion.attackTarget->x-from.x,motion.attackTarget->y-from.y};
    const SDL_FPoint art{sign*(contact.x-origin.x)*scale,(contact.y-origin.y)*scale};
    const float distance = std::hypot(aim.x,aim.y);
    const float stretch = beam ? std::max(0.18f,std::sqrt(std::max(0.0f,distance*distance-art.y*art.y))/std::abs(art.x))
                               : std::clamp(distance/std::hypot(art.x,art.y),0.7f,1.0f);
    const float angle = std::atan2(aim.y,aim.x)-std::atan2(art.y,art.x*stretch);
    const float travel = std::clamp((motion.phase-0.27f)/0.23f,0.0f,1.0f);
    const float correction = travel*(distance-std::hypot(art.x*stretch,art.y))/std::max(1.0f,distance);
    const SDL_FRect src{static_cast<float>(frame%clip.columns*clip.width),
                        static_cast<float>(clip.top+frame/clip.columns*clip.height),
                        static_cast<float>(clip.width),static_cast<float>(clip.height)};
    const float x=pivot.x+origin.x;
    const SDL_FPoint center{(mirror ? clip.width-x : x)*scale*stretch,(pivot.y+origin.y)*scale};
    const SDL_FRect dst{std::round(from.x+aim.x*correction-center.x),std::round(from.y+aim.y*correction-center.y),
                        src.w*scale*stretch,src.h*scale};
    SDL_RenderTextureRotated(renderer,shots.get(),&src,&dst,angle*180/SDL_PI_F,&center,flip);
}

static void drawImpact(SDL_Renderer* renderer, const UnitMotion& motion, float scale) {
    if (!motion.attackTarget || motion.phase<0.5f || motion.phase>0.61f) return;
    const auto target=*motion.attackTarget;
    const float progress=std::max(0.0f,(motion.phase-0.5f)/0.11f);
    const float radius=(3+progress*6)*scale;
    SDL_SetRenderDrawColor(renderer,255,197,86,255);
    for (float dx : {-1.0f,1.0f}) for (float dy : {-1.0f,1.0f})
        FigureAnimations::pixelLine(renderer,{target.x+dx*radius,target.y+dy*radius},
            {target.x+dx*(radius+scale),target.y+dy*(radius+scale)},1,scale);
    if (progress<0.6f) {
        SDL_SetRenderDrawColor(renderer,255,249,203,255);
        FigureAnimations::pixelLine(renderer,target,target,3,scale);
    }
}

static void drawArrows(SDL_Renderer* renderer, const UnitMotion& motion, SDL_FPoint foot, float scale, int variant) {
    if (!motion.attackTarget || motion.phase<0.3f || motion.phase>0.5f) return;
    const auto target=*motion.attackTarget;
    const float travel=(motion.phase-0.3f)*5;
    const SDL_FPoint start{foot.x,foot.y-16*scale};
    const float dx=target.x-start.x,dy=target.y-start.y;
    const float length=std::max(1.0f,std::hypot(dx,dy));
    const float arc=4*travel*(1-travel)*scale;
    const int spread=variant==0?0:1;
    for (int i=-spread;i<=spread;++i) {
        const float side=i*9*arc, height=variant==2 ? 31*arc : 0;
        const SDL_FPoint head{start.x+travel*dx-side*dy/length,start.y+travel*dy+side*dx/length-height};
        const float vx=dx, vy=dy+(variant==2 ? 124*(2*travel-1)*scale : 0);
        const float size=10*scale/std::max(1.0f,std::hypot(vx,vy));
        const SDL_FPoint tail{head.x-vx*size,head.y-vy*size};
        SDL_SetRenderDrawColor(renderer,52,35,49,255);
        FigureAnimations::pixelLine(renderer,tail,head,3,scale);
        SDL_SetRenderDrawColor(renderer,255,215,132,255);
        FigureAnimations::pixelLine(renderer,tail,head,1,scale);
        SDL_SetRenderDrawColor(renderer,242,255,204,255);
        FigureAnimations::pixelLine(renderer,head,head,2,scale);
    }
}

Atlas::Atlas(SDL_Renderer* renderer, int onlyKind) : onlyKind(onlyKind),
    gestures(renderer,false,onlyKind<0 || (onlyKind>=StrategyCampaign::Worker && onlyKind<=StrategyCampaign::DarkMarshal)),
    beeArt(renderer,onlyKind<0 || onlyKind==StrategyCampaign::Bee) {
    if (onlyKind<0 || onlyKind==StrategyCampaign::Dragonfly)
        dragonfly=FigureAnimations::load(renderer,"assets/dragonfly_sprites.png");
    if (onlyKind <= StrategyCampaign::Tower) {
        const auto path = getAssetPath("assets/camp_buildings.png");
        buildingTexture = IMG_LoadTexture(renderer, path.c_str());
        if (buildingTexture) SDL_SetTextureScaleMode(buildingTexture, SDL_SCALEMODE_NEAREST);
    }
    if (onlyKind < 0 || (onlyKind >= StrategyCampaign::Worker && onlyKind <= StrategyCampaign::DarkMarshal)) {
        swimTexture = SwimSprites::load(renderer);
        const auto path = getAssetPath("assets/roster_camp.png");
        unitTexture = IMG_LoadTexture(renderer, path.c_str());
        if (unitTexture) SDL_SetTextureScaleMode(unitTexture, SDL_SCALEMODE_NEAREST);
        else SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
    }
    if (onlyKind < 0 || onlyKind == StrategyCampaign::DarkMarshal) {
        marshalCracks = loadCracks(renderer, "assets/marshal_cracks.png");
        marshalSwimCracks = loadCracks(renderer, "assets/marshal_swim_cracks.png");
        marshalVines = loadCracks(renderer, "assets/marshal_vines.png");
    }
    for (std::size_t faction = 0; faction < textures.size(); ++faction) {
        for (std::size_t kind = 0; kind < sprites.size(); ++kind) {
            if (onlyKind >= 0 && static_cast<int>(kind) != onlyKind) continue;
            if (kind > StrategyCampaign::Depot || (kind <= StrategyCampaign::Tower && buildingTexture)) continue;
            const auto unitKind = static_cast<StrategyCampaign::Kind>(kind);
            textures[faction][kind] = bake(renderer, design(unitKind, faction != 0), accents[unitKind], faction != 0);
        }
    }
}

Atlas::~Atlas() {
    if (dragonfly) SDL_DestroyTexture(dragonfly);
    if (buildingTexture) SDL_DestroyTexture(buildingTexture);
    if (swimTexture) SDL_DestroyTexture(swimTexture);
    if (unitTexture) SDL_DestroyTexture(unitTexture);
    if (marshalCracks) SDL_DestroyTexture(marshalCracks);
    if (marshalSwimCracks) SDL_DestroyTexture(marshalSwimCracks);
    if (marshalVines) SDL_DestroyTexture(marshalVines);
    for (const auto& faction : textures)
        for (auto* texture : faction) if (texture) SDL_DestroyTexture(texture);
}

void Atlas::drawVines(SDL_Renderer* renderer, SDL_FPoint foot, float zoom, float progress) const {
    if (!marshalVines || zoom <= 0) return;
    constexpr float cell = 48.0f;
    const auto frame = std::min(6, static_cast<int>(std::clamp(progress,0.0f,1.0f)*7));
    const float scale = 1.15f * zoom;
    const SDL_FRect source{frame*cell,0,cell,cell};
    const SDL_FRect target{std::round(foot.x-24*scale),std::round(foot.y-36*scale),cell*scale,cell*scale};
    SDL_RenderTexture(renderer,marshalVines,&source,&target);
}

SDL_FRect Atlas::spriteBounds(StrategyCampaign::Kind kind, bool enemy, SDL_FPoint foot, float pixelSize, TroopLook look) const {
    if (look!=TroopLook::Standard) {
        const float scale=pixelSize/2;
        if (look==TroopLook::Brummfels) return {foot.x-31*scale,foot.y-66*scale,62*scale,69*scale};
        const float lift=StrategyCampaign::flying(kind)?12*scale:0;
        return {foot.x-24*scale,foot.y-46*scale-lift,48*scale,48*scale};
    }
    if (StrategyCampaign::extraFighter(kind)) {
        const float scale=pixelSize/2;
        const float width=kind==StrategyCampaign::Scout?44:kind==StrategyCampaign::Bee?56:64;
        const float height=kind==StrategyCampaign::Scout?56:kind==StrategyCampaign::Bee?56:66;
        return {foot.x-width*scale/2,foot.y-height*scale,width*scale,height*scale};
    }
    constexpr std::array buildingScale{1.75f, 1.65f, 1.5f, 1.9f, 1.5f};
    if (StrategyCampaign::structure(kind)) pixelSize *= buildingScale[kind];
    if (kind == StrategyCampaign::DarkMarshal) pixelSize *= 1.45f;
    if (unitColumn(kind, enemy) < 0) return bounds(design(kind, enemy), foot, pixelSize);
    const float size = 24.0f * pixelSize;
    return {foot.x - size / 2.0f, foot.y - size, size, size};
}

void Atlas::draw(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot, float pixelSize,
                 SDL_Color tint, UnitMotion motion) const {
    if (onlyKind >= 0 && entity.kind != onlyKind) return;
    if (entity.kind==StrategyCampaign::Scout && motion.look==TroopLook::Standard)
        motion.look=TroopLook::Funkohr;
    if (motion.look!=TroopLook::Standard) {
        const auto index=static_cast<std::size_t>(motion.look);
        const auto& texture=troopTextures.at(index);
        const float elapsed=idleClock+entity.id*0.17f;
        const float scale=pixelSize/2;
        const bool left=motion.heading.x<0;
        const auto flip=left ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
        using namespace RosterSprites;
        if (motion.look==TroopLook::Brummfels) {
            auto pose=idle(std::span(brummfels.clips).first<5>(),elapsed);
            if (motion.clip==UnitClip::Attack || motion.clip==UnitClip::Spin) pose={5,motion.phase};
            else if (motion.clip==UnitClip::Walk || motion.clip==UnitClip::Swim) pose={6,motion.phase};
            texture.draw(renderer,brummfels,pose,foot,scale,flip,tint);
            return;
        }
        static constexpr std::array sheets{
            &strohwick, &kurbio, &knolle, &maisglut, &floraquell,
            &kesselschnecke, &windlaeufer, &hammerschmiedin, &uhrwerkkauz, &magnetkrabbe,
            &mooshirsch, &fuchs, &eichel, &giftfrosch, &pilzqualle,
            &mondweberin, &postkoi, &riffwart, &funkohr, &sturmrochen
        };
        static_assert(sheets.size()+1==static_cast<int>(TroopLook::Brummfels));
        const auto& sheet=*sheets[index-1];
        const bool air=StrategyCampaign::flying(entity.kind);
        if (air) foot.y-=12*scale;
        auto pose=idle(std::span(sheet.clips).first<5>(),elapsed);
        const auto variant=attackArtwork(motion);
        const auto strike=groveStrike(index,variant);
        switch (motion.clip) {
            case UnitClip::Attack:
            case UnitClip::Spin: {
                pose={5+variant,hitPhase(motion.phase,sheet.clips[5+variant],strike.frame)};
                if (strike.shot<0 && strike.point.x && motion.attackTarget) {
                    const float u=std::clamp(1.0f-std::abs(motion.phase-0.5f)*3.0f,0.0f,1.0f);
                    const float weight=u*u*(3-2*u);
                    foot.x=std::lerp(foot.x,motion.attackTarget->x-(left?-1:1)*(strike.point.x-37)*scale,weight);
                    foot.y=std::lerp(foot.y,motion.attackTarget->y+(air?56-strike.point.y:22)*scale,weight);
                }
                break;
            }
            case UnitClip::Walk: pose={air && left ? 9 : 8,motion.phase}; break;
            case UnitClip::Swim: pose={9,motion.phase}; break;
            case UnitClip::SwimIdle: pose={9,std::fmod(elapsed*1000/sheet.clips[9].duration(),1.0f)}; break;
            case UnitClip::Idle: break;
        }
        texture.draw(renderer,sheet,pose,foot,scale,flip,tint);
        if (motion.clip==UnitClip::Attack || motion.clip==UnitClip::Spin) {
            if (strike.shot>=0) {
                auto aim=motion;
                if (strike.ground && aim.attackTarget)
                    aim.attackTarget->y+=(strike.point.y-34)*scale;
                drawShot(renderer,{strike.shot,pose.phase},foot,{18,strike.releaseY-56},
                         {strike.point.x-37,strike.point.y-56},scale,aim,strike.beam);
            }
            drawImpact(renderer,motion,scale);
        }
        return;
    }
    if (StrategyCampaign::extraFighter(entity.kind)) {
        drawExtraFighter(renderer,entity,foot,pixelSize/2,tint,motion);
        return;
    }
    const int column = unitColumn(entity.kind, entity.enemy);
    if (column >= 0) {
        auto direction = SpriteSequence::facing(motion.heading);
        const bool corrupted = entity.kind == StrategyCampaign::DarkMarshal;
        const float size = corrupted ? 1.45f : 1.0f;
        const Uint8 cracksAlpha = corrupted ? corruptionAlpha() : 0;
        if (swimTexture && (motion.clip == UnitClip::Swim || motion.clip == UnitClip::SwimIdle)) {
            const int frame = motion.clip == UnitClip::Swim ? SpriteSequence::walkingFrame(motion.phase) : 0;
            SDL_SetTextureColorMod(swimTexture, tint.r, tint.g, tint.b);
            SwimSprites::draw(renderer, swimTexture, column + 1, frame, direction, foot, pixelSize * SpriteSequence::unitSpriteScale * size);
            if (marshalSwimCracks && cracksAlpha) {
                SDL_SetTextureAlphaMod(marshalSwimCracks, cracksAlpha);
                SDL_SetTextureColorMod(marshalSwimCracks, tint.r, tint.g, tint.b);
                SwimSprites::draw(renderer, marshalSwimCracks, 0, frame, direction, foot, pixelSize * SpriteSequence::unitSpriteScale * size);
            }
            return;
        }
        const float gestureScale=pixelSize*SpriteSequence::unitSpriteScale*size;
        const auto drawCracks = [&](int frame) {
            if (marshalCracks && cracksAlpha) {
                SDL_SetTextureAlphaMod(marshalCracks,cracksAlpha);
                SDL_SetTextureColorMod(marshalCracks,tint.r,tint.g,tint.b);
                SpriteSequence::draw(renderer,marshalCracks,frame,direction.row,foot,gestureScale,direction.flip);
            }
        };
        if (motion.clip==UnitClip::Idle &&
            gestures.drawIdle(renderer,column+1,direction,foot,gestureScale,
                              idleClock+column*0.37f+entity.id*0.11f,tint)) {
            drawCracks(0);
            return;
        }
        if (motion.clip==UnitClip::Attack) {
            const int variant=std::clamp(motion.attackVariant,0,corrupted?4:2);
            const float phase=campPhase(motion.phase,column,variant);
            if (gestures.drawAttack(renderer,column+1,variant,direction,foot,gestureScale,phase,tint)) {
                if (entity.kind==StrategyCampaign::Archer)
                    drawArrows(renderer,motion,foot,gestureScale,variant);
                if (corrupted && variant>=3) {
                    static constexpr SDL_FPoint hands[5]{{0,-6},{-17,-7},{-20,-13},{-21,-11},{0,-32}};
                    static constexpr SDL_FPoint rain[5]{{0,30},{-61,0},{-64,-18},{-61,-33},{0,-70}};
                    const auto point=variant==3 ? hands[direction.row] : rain[direction.row];
                    const SDL_FPoint anchor{foot.x+(direction.flip==SDL_FLIP_HORIZONTAL?-point.x:point.x)*gestureScale,
                                            foot.y+point.y*gestureScale};
                    drawShot(renderer,{RosterSprites::marshalShots+variant-3,phase},anchor,{},
                             {variant==3?-68.0f:0.0f,0},gestureScale,motion,true);
                }
                drawImpact(renderer,motion,pixelSize/2);
                return;
            }
        }
        if (!unitTexture) return;
        int frame = 0;
        if (motion.clip == UnitClip::Walk) frame = SpriteSequence::walkingFrame(motion.phase);
        if (motion.clip == UnitClip::Attack || motion.clip == UnitClip::Spin)
            frame = SpriteSequence::attackFrame(motion.phase);
        if (motion.clip == UnitClip::Spin && column >= 1 && column <= 3)
            direction = {SpriteSequence::directions, SDL_FLIP_NONE};
        SDL_SetTextureColorMod(unitTexture, tint.r, tint.g, tint.b);
        constexpr int unitsPerBlock = 4; // Matches tools/export_original_characters.py.
        SpriteSequence::draw(renderer, unitTexture, column / unitsPerBlock * SpriteSequence::columns + frame,
                             column % unitsPerBlock * SpriteSequence::rowsPerUnit + direction.row,
                             foot, pixelSize * SpriteSequence::unitSpriteScale * size, direction.flip);
        drawCracks(frame);
        return;
    }
    auto* texture = textures[entity.enemy][entity.kind];
    SDL_FRect source{};
    if (buildingTexture && entity.kind <= StrategyCampaign::Tower) {
        const auto& sprite = design(entity.kind, entity.enemy);
        texture = buildingTexture;
        source = {static_cast<float>(entity.kind) * 64.0f, entity.enemy ? 56.0f : 0.0f,
                  sprite.width * 2.0f, sprite.height * 2.0f};
    }
    if (!texture) return;
    const auto box = spriteBounds(entity.kind, entity.enemy, foot, pixelSize);
    const float x = std::round(box.x), y = std::round(box.y);
    const SDL_FRect pixels{x, y, std::round(box.x + box.w) - x, std::round(box.y + box.h) - y};
    if (pixels.w <= 0 || pixels.h <= 0) return;
    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    SDL_RenderTexture(renderer, texture, source.w > 0 ? &source : nullptr, &pixels);
}

void Atlas::drawExtraFighter(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot,
                              float scale, SDL_Color tint, const UnitMotion& motion) const {
    const auto kind=entity.kind;
    const float elapsed=idleClock+entity.id*0.17f;
    const bool attacking=motion.clip==UnitClip::Attack || motion.clip==UnitClip::Spin;
    const float phase=attacking?std::clamp(motion.phase,0.0f,1.0f):-1.0f;
    const bool left=motion.heading.x<0;
    const auto flip=left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE;
    // Cycle artwork from the existing attack counter. Combat still owns timing and targeting.
    const int variant=attackArtwork(motion);
    if (kind==StrategyCampaign::Bee) {
        if (motion.clip==UnitClip::Idle || (attacking && variant>0)) {
            const auto& sheet=RosterSprites::bee;
            const int index=variant==2 ? 5 : 6;
            const auto pose=attacking ? RosterSprites::Pose{index,hitPhase(phase,sheet.clips[index],variant==2?33:24)}
                                      : RosterSprites::idle(std::span(sheet.clips).first<5>(),elapsed);
            const SDL_FPoint center{foot.x,foot.y-30*scale};
            if (beeGestures.draw(renderer,sheet,pose,center,scale,flip,tint)) {
                if (attacking) {
                    if (variant==2)
                        drawShot(renderer,{RosterSprites::beeShots,pose.phase},center,{16,0},{84,17},scale,motion);
                    else
                        drawShot(renderer,{RosterSprites::beeShots+1,pose.phase},center,{18,-33},{48,35},scale,motion);
                    drawImpact(renderer,motion,scale);
                }
                return;
            }
        }
        const float pulse=attacking ? hitPhase(phase,variant==0?19.5f/37:24.5f/43) : phase;
        if (attacking && variant==0 && motion.attackTarget) {
            // Dash carries its own impact flash and trail. The bee returns to its normal hover.
            const float u=std::clamp(1.0f-std::abs(phase-0.5f)*3.0f,0.0f,1.0f);
            const float weight=u*u*(3-2*u);
            const float bob=2*std::sin(elapsed*6.2831853f/1.2f);
            foot.x=std::lerp(foot.x,motion.attackTarget->x+(left?91:-91)*scale,weight);
            foot.y=std::lerp(foot.y,motion.attackTarget->y-(3+bob)*scale,weight);
        }
        beeArt.draw(renderer,foot,scale,left,elapsed,pulse,variant,std::nullopt,
                    static_cast<unsigned>(entity.id)*0x9e3779b9u+motion.attackSeed,tint);
        if (attacking) drawImpact(renderer,motion,scale);
        return;
    }
    if (kind==StrategyCampaign::Dragonfly && dragonfly) {
        if (motion.clip==UnitClip::Idle || (attacking && variant>0)) {
            const auto& sheet=RosterSprites::dragonfly;
            const auto pose=attacking ? RosterSprites::Pose{4+variant,
                                          hitPhase(phase,sheet.clips[4+variant],variant==1?31:27)}
                                      : RosterSprites::idle(std::span(sheet.clips).first<5>(),elapsed);
            const SDL_FPoint center{foot.x,foot.y-33*scale};
            if (dragonflyGestures.draw(renderer,sheet,pose,center,scale,flip,tint)) {
                if (attacking) {
                    drawShot(renderer,{RosterSprites::dragonflyShots+variant-1,pose.phase},center,{20,0},
                             variant==1 ? SDL_FPoint{124,9} : SDL_FPoint{136,0},scale,motion);
                    drawImpact(renderer,motion,scale);
                }
                return;
            }
        }
        const SDL_FPoint center{foot.x,foot.y+(-33+2*std::sin(elapsed*6.2831853f/1.92f))*scale};
        const int frame=attacking?std::min(55,static_cast<int>(hitPhase(phase,22.5f/56)*56)):static_cast<int>(elapsed/0.06f)%32;
        FigureAnimations::drawCell(renderer,dragonfly,attacking?32+frame:frame,8,64,64,{32,32},
                                   center,scale,flip,tint);
        if (attacking && motion.attackTarget) {
            for (std::size_t eye=0;eye<2;++eye) {
                const auto lens=FigureTiming::dragonflyLasers[frame][eye];
                if (lens.reach<=0) continue;
                const SDL_FPoint from{center.x+(left?-lens.x:lens.x)*scale,center.y+lens.y*scale};
                const SDL_FPoint target{motion.attackTarget->x,motion.attackTarget->y+(eye==0?-3:3)*scale};
                const SDL_FPoint to{std::lerp(from.x,target.x,lens.reach),std::lerp(from.y,target.y,lens.reach)};
                SDL_SetRenderDrawColor(renderer,116,16,35,255);
                FigureAnimations::pixelLine(renderer,from,to,5,scale);
                SDL_SetRenderDrawColor(renderer,255,54,35,255);
                FigureAnimations::pixelLine(renderer,from,to,3,scale);
                SDL_SetRenderDrawColor(renderer,255,242,196,255);
                FigureAnimations::pixelLine(renderer,from,to,1,scale);
            }
            drawImpact(renderer,motion,scale);
        }
        return;
    }
}

int Atlas::unitColumn(StrategyCampaign::Kind kind, bool enemy) const {
    using Campaign = StrategyCampaign;
    if (kind < Campaign::Worker) return -1;
    if (!enemy) return kind <= Campaign::Spark ? kind - Campaign::Worker : -1;
    if (kind == Campaign::Worker) return 6;
    if (kind == Campaign::DarkMarshal) return 7;
    return kind >= Campaign::Guard ? kind - Campaign::Worker : -1;
}

} // namespace StrategySprites
