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

Atlas::Atlas(SDL_Renderer* renderer, int onlyKind) : onlyKind(onlyKind),
    gestures(renderer,false,onlyKind<0 || (onlyKind>=StrategyCampaign::Worker && onlyKind<=StrategyCampaign::DarkMarshal)),
    beeArt(renderer,onlyKind<0 || onlyKind==StrategyCampaign::Bee) {
    if (onlyKind<0 || onlyKind==StrategyCampaign::Dragonfly)
        dragonfly=FigureAnimations::load(renderer,"assets/dragonfly_sprites.png");
    if (onlyKind<0 || onlyKind==StrategyCampaign::Scout) {
        scout=FigureAnimations::load(renderer,"assets/character_animation.png");
        scoutSide=FigureAnimations::load(renderer,"assets/scout_side_idle.png");
        scoutAttack=FigureAnimations::load(renderer,"assets/scout_combat.png");
    }
    if (onlyKind <= StrategyCampaign::Tower) {
        const auto path = getAssetPath("assets/camp_buildings.png");
        buildingTexture = IMG_LoadTexture(renderer, path.c_str());
        if (buildingTexture) SDL_SetTextureScaleMode(buildingTexture, SDL_SCALEMODE_NEAREST);
    }
    if (onlyKind < 0 || (onlyKind >= StrategyCampaign::Worker && onlyKind <= StrategyCampaign::DarkMarshal)) {
        swimTexture = SwimSprites::load(renderer);
        const auto path = getAssetPath("assets/camp_unit_sprites.png");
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
    if (scout) SDL_DestroyTexture(scout);
    if (scoutSide) SDL_DestroyTexture(scoutSide);
    if (scoutAttack) SDL_DestroyTexture(scoutAttack);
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

SDL_FRect Atlas::spriteBounds(StrategyCampaign::Kind kind, bool enemy, SDL_FPoint foot, float pixelSize) const {
    if (StrategyCampaign::extraFighter(kind)) {
        const float scale=pixelSize/2;
        if (kind==StrategyCampaign::Brummfels) return {foot.x-31*scale,foot.y-66*scale,62*scale,69*scale};
        if (kind>=StrategyCampaign::Strohwick) {
            const float lift=StrategyCampaign::flying(kind)?12*scale:0;
            return {foot.x-24*scale,foot.y-46*scale-lift,48*scale,48*scale};
        }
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
        if (motion.clip==UnitClip::Attack &&
            gestures.drawAttack(renderer,column+1,motion.attackVariant,direction,foot,gestureScale,motion.phase,tint)) {
            if (motion.attackVariant<3) drawCracks(SpriteSequence::attackFrame(motion.phase));
            return;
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
    using Campaign = StrategyCampaign;
    using namespace RosterSprites;
    if (kind>=Campaign::Strohwick) {
        const auto& texture=roster[kind-Campaign::Bee];
        const bool moving=motion.clip==UnitClip::Walk || motion.clip==UnitClip::Swim;
        if (kind==Campaign::Brummfels) {
            auto pose=idle(std::span(brummfels.clips).first<5>(),elapsed);
            if (motion.clip==UnitClip::Attack) pose={5,phase};
            else if (moving) pose={6,motion.phase};
            texture.draw(renderer,brummfels,pose,foot,scale,flip,tint);
            return;
        }
        static constexpr std::array sheets{
            &strohwick, &kurbio, &knolle, &maisglut, &floraquell,
            &kesselschnecke, &windlaeufer, &hammerschmiedin, &uhrwerkkauz, &magnetkrabbe,
            &mooshirsch, &fuchs, &eichel, &giftfrosch, &pilzqualle,
            &mondweberin, &postkoi, &riffwart, &funkohr, &sturmrochen
        };
        static_assert(sheets.size()==Campaign::Brummfels-Campaign::Strohwick);
        const auto& sheet=*sheets[kind-Campaign::Strohwick];
        const bool air=Campaign::flying(kind);
        if (air) foot.y-=12*scale;
        auto pose=idle(std::span(sheet.clips).first<5>(),elapsed);
        if (attacking) pose={5+std::max(0,motion.attackVariant)%3,phase};
        else if (motion.clip==UnitClip::SwimIdle)
            pose={9,std::fmod(elapsed*1000/sheet.clips[9].duration(),1.0f)};
        else if (moving) {
            const bool alternate=motion.clip==UnitClip::Swim || (air && motion.phase>=1);
            pose={alternate?9:8,std::fmod(motion.phase,1.0f)};
        }
        texture.draw(renderer,sheet,pose,foot,scale,flip,tint);
        return;
    }
    if (kind==Campaign::Bee && (motion.clip==UnitClip::Idle || (attacking && motion.attackVariant==2))) {
        const auto pose=attacking ? Pose{5,phase} : idle(std::span(bee.clips).first<5>(),elapsed);
        if (roster[kind-Campaign::Bee].draw(renderer,bee,pose,{foot.x,foot.y-30*scale},scale,flip,tint)) return;
    }
    if (kind==Campaign::Dragonfly && (motion.clip==UnitClip::Idle || (attacking && motion.attackVariant>0))) {
        const auto& sheet=RosterSprites::dragonfly;
        const auto pose=attacking ? Pose{4+motion.attackVariant,phase} : idle(std::span(sheet.clips).first<5>(),elapsed);
        if (roster[kind-Campaign::Bee].draw(renderer,sheet,pose,{foot.x,foot.y-33*scale},scale,flip,tint)) return;
    }
    if (kind==StrategyCampaign::Bee) {
        beeArt.draw(renderer,foot,scale,left,elapsed,phase,motion.attackVariant,motion.attackTarget,
                    static_cast<unsigned>(entity.id)*0x9e3779b9u+motion.attackSeed,tint);
        return;
    }
    if (kind==StrategyCampaign::Dragonfly && dragonfly) {
        const SDL_FPoint center{foot.x,foot.y+(-33+2*std::sin(elapsed*6.2831853f/1.92f))*scale};
        const int frame=attacking?std::min(55,static_cast<int>(phase*56)):static_cast<int>(elapsed/0.06f)%32;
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
        }
        return;
    }
    if (kind!=StrategyCampaign::Scout || !scout) return;
    const int direction=SpriteSequence::facing(motion.heading).row;
    const bool rear=direction>=3;
    if (attacking && scoutAttack) {
        const int frame=(rear?6:0)+std::min(5,static_cast<int>(phase*6));
        FigureAnimations::drawCell(renderer,scoutAttack,frame,6,48,40,{24,34},foot,scale*2,flip,tint);
        return;
    }
    const bool swimming=motion.clip==UnitClip::Swim || motion.clip==UnitClip::SwimIdle;
    if (swimming) {
        const int frame=motion.clip==UnitClip::Swim?static_cast<int>(motion.phase*8)%8:0;
        FigureAnimations::drawCell(renderer,scout,16+frame,4,32,32,{16,28},foot,scale*2,flip,tint);
    } else if (motion.clip==UnitClip::Walk) {
        const int frame=(rear?36:4)+static_cast<int>(motion.phase*8)%8;
        FigureAnimations::drawCell(renderer,scout,frame,4,32,32,{16,30},foot,scale*2,flip,tint);
    } else if (direction==2 && scoutSide) {
        FigureAnimations::drawCell(renderer,scoutSide,static_cast<int>(elapsed*5)%4,4,32,32,{16,30},
                                   foot,scale*2,flip,tint);
    } else {
        const int frame=(rear?32:0)+static_cast<int>(elapsed*5)%4;
        FigureAnimations::drawCell(renderer,scout,frame,4,32,32,{16,30},foot,scale*2,flip,tint);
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
