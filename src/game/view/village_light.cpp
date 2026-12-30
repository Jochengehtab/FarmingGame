#include "village_light.h"
#include "bee_shadows.h"
#include "game/model/village_builders.h"
#include "engine/view/figure_animations.h"
#include <numbers>

VillageLight::VillageLight(SDL_Renderer* r)
    : renderer(r),texture(FigureAnimations::load(r,"assets/village_light.png"),SDL_DestroyTexture),
      figures(FigureAnimations::load(r,"assets/figure_shadows.png"),SDL_DestroyTexture),
      torch(FigureAnimations::load(r,"assets/builder_lamp.png"),SDL_DestroyTexture) {
    if (torch) SDL_SetTextureBlendMode(torch.get(),SDL_BLENDMODE_ADD);
}

void VillageLight::projection(SDL_Vertex* quad,SDL_FRect uv,SDL_FPoint foot,float width,
                              float height,const Daylight& sky,float opacity,float lift) {
    for (int i=0;i<4;++i) {
        const float u=i==1 || i==2 ? 1.f:0.f;
        const float t=i<2 ? 1.f:0.f;
        const float h=height*t+lift;
        quad[i]={{foot.x+(u-.5f)*width+sky.cast.x*h,foot.y+sky.cast.y*h},
                 {0,0,0,sky.strength*opacity*(1-.35f*t)},
                 {uv.x+uv.w*u,uv.y+uv.h*(1-t)}};
    }
}

VillageLight::Figure VillageLight::figureFor(StrategyCampaign::Kind kind,bool enemy) {
    using C=StrategyCampaign;
    switch (kind) {
        case C::Worker: return enemy ? Picker : Worker;
        case C::Blade: return Blade;
        case C::Shield: return Shield;
        case C::Spark: return Spark;
        case C::Bee: return Bee;
        case C::Dragonfly: return Dragonfly;
        case C::DarkMarshal: return Marshal;
        case C::Guard: return Guard;
        case C::Archer: return Archer;
        default: return Scout;
    }
}

void VillageLight::cast(SDL_FPoint foot,float zoom,Figure figure,const SpriteSequence::Cell& body,float lift) const {
    if (body.texture) figureShadow(foot,zoom,figure,body.flip==SDL_FLIP_HORIZONTAL,lift,{},1,&body);
}

void VillageLight::figureShadow(SDL_FPoint foot,float zoom,Figure figure,bool left,float lift,
                                RosterSprites::Pose pose,int level,const SpriteSequence::Cell* body) const {
    if (!figures || zoom<=0) return;
    // Width, height and distance of the lower edge above the ground.
    struct Size { float width,height,clearance=0; };
    static constexpr Size sizes[]{
        {37,41},{34,37},{38,37},{36,36},{36,38},{43,29,16},{48,26,20},{51,54},
        {37,41},{37,37},{36,36},{59,57},{32,34},{33,34},{33,37}
    };
    static_assert(std::size(sizes)==Scout+1);
    const auto [width,height,clearance]=sizes[figure];
    const bool project=zoom>=.24f && sky.strength>.02f;
    SDL_Texture* mask=figures.get();
    SDL_FRect uv{(figure%4)*.25f,(figure/4)*.25f,.25f,.25f};
    if (!body && figure==Bee && pose.index>=0 && pose.index<int(RosterSprites::bee.clips.size())) {
        const auto frame=RosterSprites::bee.clips[pose.index].frame(pose.phase);
        const auto& cel=BeeShadows::frames[std::clamp(level,1,3)-1][BeeShadows::offsets[pose.index]+frame];
        foot.x+=(left ? -cel.x : cel.x)*zoom;
        lift-=cel.y;
        if (project) {
            if (!beeShadows) beeShadows.reset(FigureAnimations::load(renderer,"assets/bee_shadows.png"));
            if (beeShadows) {
                mask=beeShadows.get();
                constexpr int cols=BeeShadows::columns,rows=BeeShadows::rows;
                uv={(cel.cell%cols)/float(cols),(cel.cell/cols)/float(rows),1.f/cols,1.f/rows};
            }
        }
    }
    const float h=std::max(0.f,lift+clearance);
    const bool flying=clearance>0;
    const auto ground=SDL_FPoint{std::floor(foot.x+.5f),std::floor(foot.y+.5f)};
    const float contactWidth=std::max(4.f,std::round(width*zoom*(flying?.78f:.94f)));
    const float contactHeight=std::max(2.f,std::round(contactWidth*.34f));
    // Keep a soft contact shadow even when the sun is on the horizon. For
    // airborne units it travels with the middle of the projected silhouette.
    const float airborne=flying ? 1.f : std::min(h/height,1.f);
    const float offset=(h+height*.5f*airborne)*zoom;
    const SDL_FPoint center{ground.x+offset*sky.cast.x,ground.y+offset*sky.cast.y};
    const float strength=flying ? .57f : 1.15f-.65f*airborne;
    SDL_Vertex quads[16];
    const auto ring=[&](int index,float y,float w,float dh,float alpha) {
        const float u=(70-w*.5f)/80, v=y/80;
        const float x0=std::floor(center.x-contactWidth*w/40+.5f);
        const float y0=std::floor(center.y-contactHeight*dh/16+.5f);
        const float dx=std::max(2.f,std::round(contactWidth*w/20));
        const float dy=std::max(1.f,std::round(contactHeight*dh/8));
        for (int i=0;i<4;++i) {
            const float a=i==1 || i==2 ? 1.f : 0.f,b=i>=2 ? 1.f : 0.f;
            quads[index*4+i]={{x0+a*dx,y0+b*dy},{.12f,.18f,.23f,alpha*strength},{u+a*w/80,v+b*dh/80}};
        }
    };
    ring(0,60,20,8,.12f);
    ring(1,69,16,6,.15f);
    ring(2,76,10,4,.18f);
    int count=3;
    // At overview scale a small oval reads more clearly than a one-pixel pose.
    if (project) {
        if (body) {
            // The cell includes transparent margins. Fold its actual baseline
            // onto the ground so jumps, bent knees and asymmetric grips keep
            // their position when the atlas is flipped.
            mask=body->texture;
            const auto src=body->source,dst=body->target;
            uv={src.x/mask->w,src.y/mask->h,src.w/mask->w,src.h/mask->h};
            projection(quads+12,uv,{dst.x+dst.w*.5f,ground.y},dst.w,dst.h,sky,
                       flying?.39f:.41f,ground.y-dst.y-dst.h);
        } else if (mask==beeShadows.get()) {
            // The 56x48 wing cell has 18 pixels below the thorax, 30 above.
            projection(quads+12,uv,ground,56*zoom,48*zoom,sky,.39f,std::max(0.f,12+lift)*zoom);
        } else projection(quads+12,uv,ground,width*zoom,height*zoom,sky,flying?.39f:.41f,h*zoom);
        if (left) for (int i=12;i<16;++i) quads[i].tex_coord.x=2*uv.x+uv.w-quads[i].tex_coord.x;
        if (mask==figures.get()) ++count;
    }
    constexpr int indices[]{0,1,2,0,2,3,4,5,6,4,6,7,8,9,10,8,10,11,12,13,14,12,14,15};
    SDL_RenderGeometry(renderer,figures.get(),quads,count*4,indices,count*6);
    if (mask!=figures.get()) SDL_RenderGeometry(renderer,mask,quads+12,4,indices,6);
}

void VillageLight::cartShadow(SDL_FPoint foot,float zoom,float height,float width) const {
    if (!texture || sky.strength<.02f || zoom<.25f) return;
    SDL_Vertex quad[4];
    projection(quad,{5/6.f,.75f,1/6.f,.25f},foot,width*zoom,height*zoom,sky,.28f);
    constexpr int indices[]{0,1,2,0,2,3};
    SDL_RenderGeometry(renderer,texture.get(),quad,4,indices,6);
}

void VillageLight::lamp(SDL_FPoint foot,float zoom,StrategyCampaign::Kind kind,int level) {
    using C=StrategyCampaign;
    if (!texture || sky.night<.01f || kind==C::Wall) return;
    // Socket offsets in native pixels relative to the foot of the building.
    float x=0,y=-17,glowSize=zoom;
    switch (kind) {
        case C::Tower: x=9; y=-43; break;
        case C::Hall:
            x=25;
            y=-31;
            lights.push_back({{foot.x-x*zoom,foot.y+y*zoom},zoom,false});
            break;
        case C::BuilderHut: x=-12; break;
        case C::Boathouse:
            x=13;
            y=-20;
            if (level>=6) lights.push_back({{foot.x-x*zoom,foot.y+y*zoom},zoom,false});
            // Harbour beacons rise above the gate, first on the right, then on both sides.
            if (level>=7) {
                const auto beacon=[&](int side,bool tall) {
                    const float height=level>=19 ? 40.5f : level>=17 ? 41.5f : tall ? 44.5f : 43.5f;
                    lights.push_back({{foot.x+side*24*zoom,foot.y-height*zoom},zoom,false});
                };
                beacon(1,level>=13);
                if (level>=8) beacon(-1,level>=14);
            }
            break;
        case C::Workshop: x=25; break;
        case C::Infirmary:
            // The greenhouse displaces the lantern. The stone portal adds a matching pair.
            if (level<=5) { x=18.5f; y=-25; }
            else if (level==6) { x=-17.5f; y=-24; }
            else {
                x=-11.5f;
                y=-28;
                if (level>=10) lights.push_back({{foot.x-x*zoom,foot.y+y*zoom},zoom,false});
            }
            break;
        case C::Depot:
            x=-18;
            y=-16;
            // A furnace opens to the right of the tracks at level 15, then to the left.
            if (level>=15) lights.push_back({{foot.x+28.5f*zoom,foot.y-16.5f*zoom},.85f*zoom,false});
            if (level>=16) {
                lights.push_back({{foot.x-27.5f*zoom,foot.y-16.5f*zoom},.85f*zoom,false});
                glowSize=.5f*zoom; // Keep the adjacent lantern distinct from the furnace.
            }
            break;
        case C::Mine: x=-16; y=-16; break;
        default: break;
    }
    lights.push_back({{foot.x+x*zoom,foot.y+y*zoom},glowSize,false});
    if (kind!=C::Tower)
        lights.push_back({{foot.x+(kind==C::Hall || kind==C::Infirmary || kind==C::Boathouse ? 0.f:x*.5f*zoom),foot.y+4*zoom},zoom,true});
}

void VillageLight::headlamp(const VillageBuilder& worker,SDL_FPoint foot,SDL_FPoint target,float zoom) const {
    if (!torch || sky.night<=.2f || worker.motion==VillageBuilder::Idle || zoom<=0) return;
    const bool walking=worker.motion==VillageBuilder::Walking;
    const int frame=worker.cel();
    // Lens centres in the 48px cells. Both helmets use the same head poses for axe and hammer.
    constexpr SDL_FPoint work[]{{27.5f,13.5f},{26.5f,12.5f},{25.5f,11.5f},{26.5f,12.5f},
                                {27.5f,13.5f},{30.5f,15.5f},{29.5f,15.5f},{28.5f,14.5f}};
    const auto lens=walking ? SDL_FPoint{27.5f,frame%4 ? 12.5f : 13.5f} : work[frame];
    const SDL_FPoint origin{std::round(foot.x-24*zoom)+(worker.left ? 48-lens.x : lens.x)*zoom,
                            std::round(foot.y-42*zoom)+lens.y*zoom};
    // With either tool the contact point is ten pixels above the worker's feet.
    if (!walking) target.y=foot.y-10*zoom;

    const float top=64.f*frame, power=255*(sky.night-.2f)/.8f;
    const float dx=target.x-origin.x,dy=target.y-origin.y,length=std::hypot(dx,dy);
    const float width=std::clamp(length*.55f,12*zoom,30*zoom);
    const SDL_FRect beam{0,top,64,32},dest{origin.x,origin.y-width/2,length,width};
    const SDL_FPoint pivot{0,width/2};
    SDL_SetTextureAlphaMod(torch.get(),Uint8(power*(walking ? .95f : .75f)));
    if (length>0) SDL_RenderTextureRotated(renderer,torch.get(),&beam,&dest,
        std::atan2(dy,dx)*180/std::numbers::pi,&pivot,SDL_FLIP_NONE);

    const auto glow=[&](SDL_FRect src,SDL_FPoint at,float w,float h,float strength) {
        const SDL_FRect dst{at.x-w*zoom/2,at.y-h*zoom/2,w*zoom,h*zoom};
        SDL_SetTextureAlphaMod(torch.get(),Uint8(power*strength));
        SDL_RenderTexture(renderer,torch.get(),&src,&dst);
    };
    if (walking) glow({0,top+32,40,32},target,44,20,1);
    else glow({0,top+32,40,32},target,24,18,.48f);
    glow({40,top+36,24,24},origin,22,22,1);
}

// Use the same ambient light for terrain and water on both sides of the map transition.
void VillageLight::grade(SDL_Renderer* renderer,const Daylight& sky) {
    const float warm=sky.warmth, night=sky.night;
    if (warm>0 || night>0) {
        const auto channel=[](float v) { return Uint8(std::clamp(std::round(v),0.f,255.f)); };
        const SDL_Color gain{channel(255-141*night),channel(255-122*night-49*warm),channel(255-65*night-76*warm),255};
        const SDL_Color bias{channel(7*night+31*warm),channel(11*night+11*warm),channel(32*night+3*warm),255};
        const bool modulate=gain.r!=255 || gain.g!=255 || gain.b!=255;
        const bool brighten=bias.r || bias.g || bias.b;
        if (!modulate && !brighten) return;
        SDL_BlendMode blend;
        SDL_Color color;
        SDL_GetRenderDrawBlendMode(renderer,&blend);
        SDL_GetRenderDrawColor(renderer,&color.r,&color.g,&color.b,&color.a);
        if (modulate) {
            SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_MOD);
            SDL_SetRenderDrawColor(renderer,gain.r,gain.g,gain.b,255);
            SDL_RenderFillRect(renderer,nullptr);
        }
        if (brighten) {
            SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_ADD);
            SDL_SetRenderDrawColor(renderer,bias.r,bias.g,bias.b,255);
            SDL_RenderFillRect(renderer,nullptr);
        }
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_SetRenderDrawBlendMode(renderer,blend);
    }
}

void VillageLight::finish() {
    grade(renderer,sky);
    const float night=sky.night;
    if (lights.empty()) return;
    SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_ADD);
    const auto glow=[&](const Glow& lamp,SDL_FRect src,float scale,float power) {
        const float w=std::round(scale*lamp.size*src.w),h=std::round(scale*lamp.size*src.h);
        const SDL_FRect dst{std::round(lamp.center.x-w*.5f),std::round(lamp.center.y-h*.5f),w,h};
        SDL_SetTextureAlphaMod(texture.get(),Uint8(255*night*power));
        SDL_RenderTexture(renderer,texture.get(),&src,&dst);
    };
    for (const auto& lamp:lights) {
        if (lamp.pool) glow(lamp,{0,48,48,16},1.6f,.63f);
        else {
            glow(lamp,{48,0,48,48},2.1f,.42f);
            glow(lamp,{0,0,48,48},1,.9f);
        }
    }
    lights.clear();
    SDL_SetTextureAlphaMod(texture.get(),255);
    SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND);
}
