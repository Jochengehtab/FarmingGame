#include "village_light.h"
#include "engine/view/figure_animations.h"

VillageLight::VillageLight(SDL_Renderer* r)
    : renderer(r),texture(FigureAnimations::load(r,"assets/village_light.png"),SDL_DestroyTexture) {}

void VillageLight::projection(SDL_Vertex (&quad)[4],SDL_FRect uv,SDL_FPoint foot,float width,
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

void VillageLight::shadow(SDL_FPoint foot,float zoom,Shape shape,float height,float width,float lift) const {
    if (!texture || sky.strength<.02f || zoom<.25f) return;
    SDL_Vertex quad[4];
    projection(quad,{(3+int(shape))/6.f,.75f,1/6.f,.25f},foot,width*zoom,height*zoom,
               sky,shape==Wings?.21f:.28f,lift*zoom);
    constexpr int indices[]{0,1,2,0,2,3};
    SDL_RenderGeometry(renderer,texture.get(),quad,4,indices,6);
}

void VillageLight::lamp(SDL_FPoint foot,float zoom,StrategyCampaign::Kind kind) {
    using C=StrategyCampaign;
    if (!texture || sky.night<.01f || kind==C::Wall) return;
    // Use fixed sockets on the lower storey, shared across construction ranks.
    float x=0,y=-17;
    switch (kind) {
        case C::Tower: x=9; y=-43; break;
        case C::Hall:
            x=25;
            y=-31;
            lights.push_back({{foot.x-x*zoom,foot.y+y*zoom},zoom,false});
            break;
        case C::BuilderHut: x=-12; break;
        case C::Workshop: x=25; break;
        case C::Depot: x=-18; y=-16; break;
        case C::Mine: x=-16; y=-16; break;
        default: break;
    }
    lights.push_back({{foot.x+x*zoom,foot.y+y*zoom},zoom,false});
    if (kind!=C::Tower)
        lights.push_back({{foot.x+(kind==C::Hall ? 0.f:x*.5f*zoom),foot.y+4*zoom},zoom,true});
}

void VillageLight::finish() {
    // Relight the completed world, including water, the distant peaks and
    // combat effects. UI elements and the tactical map have their own colours.
    const float warm=sky.warmth, night=sky.night;
    if (warm>0 || night>0) {
        SDL_BlendMode blend;
        SDL_Color color;
        SDL_GetRenderDrawBlendMode(renderer,&blend);
        SDL_GetRenderDrawColor(renderer,&color.r,&color.g,&color.b,&color.a);
        const auto channel=[](float v) { return Uint8(std::clamp(std::round(v),0.f,255.f)); };
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_MOD);
        SDL_SetRenderDrawColor(renderer,channel(255-141*night),channel(255-122*night-49*warm),
                               channel(255-65*night-76*warm),255);
        SDL_RenderFillRect(renderer,nullptr);
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_ADD);
        SDL_SetRenderDrawColor(renderer,channel(7*night+31*warm),channel(11*night+11*warm),
                               channel(32*night+3*warm),255);
        SDL_RenderFillRect(renderer,nullptr);
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_SetRenderDrawBlendMode(renderer,blend);
    }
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
