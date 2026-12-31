#include "world_light.h"
#include "game/view/render_bands.h"
#include "game/model/world_model.h"
#include "game/view/village_light.h"
#include "game/view/visible_texture.h"
#include "game/view/water_surface.h"
#include <SDL3_image/SDL_image.h>

WorldLight::WorldLight(SDL_Renderer* r,const WorldModel& map)
    : renderer(r),width(MAP_WIDTH/map.reliefStep()),height(MAP_HEIGHT/map.reliefStep()),singleMap(map.singleMap) {
    // MCP sheet rows: day, golden hour, moon. Columns: shade, land light, water glint.
    art.reset(IMG_Load(getAssetPath("assets/map_light.png").c_str()));
    if (!art) {
        SDL_Log("Could not load map light palette: %s",SDL_GetError());
        return;
    }
    for (int y=0;y<3;++y) for (int x=0;x<3;++x) {
        auto& c=palette[y][x];
        SDL_ReadSurfacePixel(art.get(),x*11+4,y*3,&c.r,&c.g,&c.b,&c.a);
    }
    const auto& relief=map.getRelief();
    const float unit=1.f/(4*map.reliefStep());
    const auto at=[&](int x,int y) {
        return unit*relief[std::clamp(y,0,height-1)*width+std::clamp(x,0,width-1)];
    };
    samples.resize(width*height);
    horizon.resize(width*height);
    for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
        const float h=at(x,y);
        const float left=at(x-1,y),right=at(x+1,y),up=at(x,y-1),down=at(x,y+1);
        // Keep soft slopes on both sides of a stepped ridge, with contact shade in hollows.
        const float dx=.36f*(right-left)+.07f*(at(x+2,y)-at(x-2,y));
        const float dy=.36f*(down-up)+.07f*(at(x,y+2)-at(x,y-2));
        const float hollow=std::clamp((left+right+up+down)*.25f-h,0.f,1.f);
        const bool wet=map.singleMap ? h==0 : map.getWaterKindAt(float(x*PIXEL_SIZE),float(y*PIXEL_SIZE))!=WorldModel::WaterKind::None;
        const float normal=1/std::sqrt(1+dx*dx+dy*dy);
        samples[y*width+x]={h,dx*normal,dy*normal,hollow,wet};
    }
    if (r) attach(r);
}

void WorldLight::prepare(Daylight initial) {
    if (!art) return;
    sky=initial;
    initialLight.resize(width*height);
    shadePixels(initialLight.data(),width*sizeof(SDL_Color));
}

void WorldLight::attach(SDL_Renderer* r) {
    renderer=r;
    if (!art) return;
    windows.reset(SDL_CreateTextureFromSurface(renderer,art.get()));
    art.reset();
    if (windows) {
        SDL_SetTextureBlendMode(windows.get(),SDL_BLENDMODE_ADD);
        SDL_SetTextureScaleMode(windows.get(),SDL_SCALEMODE_NEAREST);
    }
    lightmap.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,width,height));
    if (!lightmap) return;
    SDL_SetTextureBlendMode(lightmap.get(),SDL_BLENDMODE_BLEND);
    // Never interpolate across the edges of an animated water pixel.
    SDL_SetTextureScaleMode(lightmap.get(),SDL_SCALEMODE_NEAREST);
    if (!initialLight.empty()) {
        ready=SDL_UpdateTexture(lightmap.get(),nullptr,initialLight.data(),width*sizeof(SDL_Color));
        cached=sky;
        std::vector<SDL_Color>().swap(initialLight);
    }
}

void WorldLight::refresh() {
    void* buffer;
    int pitch;
    if (!SDL_LockTexture(lightmap.get(),nullptr,&buffer,&pitch)) return;
    shadePixels(buffer,pitch);
    SDL_UnlockTexture(lightmap.get());
    cached=sky;
    ready=true;
}

void WorldLight::shadePixels(void* buffer,int pitch) {
    const auto color=[&](int column) {
        const auto channel=[&](Uint8 SDL_Color::* c) {
            const float sun=std::lerp(float(palette[0][column].*c),float(palette[1][column].*c),sky.warmth);
            return Uint8(std::lerp(sun,float(palette[2][column].*c),sky.night));
        };
        return SDL_Color{channel(&SDL_Color::r),channel(&SDL_Color::g),channel(&SDL_Color::b),255};
    };
    const SDL_Color shade=color(0),lit=color(1),glint=color(2);
    // March from the light towards the ground. Interpolate the horizon from
    // the previous column or row, losing one unit of height per cast vector.
    const float cx=sky.cast.x,cy=sky.cast.y;
    const bool across=std::abs(cx)>cy;
    const float major=std::max(std::abs(cx),cy);
    const int sx=cx>=0 ? 1 : -1;
    const float blend=std::min(std::abs(cx),cy)/major;
    const float drop=1/major;
    const float intensity=sky.strength;
    const float day=1-sky.night;
    const float sunlight=day*(.13f+.27f*sky.warmth);
    const float moonlight=sky.night*.20f;
    const float reflection=.30f*sky.west;
    const auto sparkle=[](float d) {
        const float a=std::max(0.f,1-26*d*d);
        return a*a;
    };
    // Only the horizon depends on the preceding scanline.
    for (int y=0;y<height;++y) {
        for (int n=0;n<width;++n) {
            const int x=sx>0?n:width-1-n;
            const int i=y*width+x;
            float above=0;
            if (n && y) {
                const float upstream=horizon[i-(across?sx:width)];
                above=std::lerp(upstream,horizon[i-width-sx],blend)-drop;
            }
            horizon[i]=std::max(above,samples[i].elevation);
        }
    }
    renderBands(height,[&](int y) {
        auto* row=reinterpret_cast<SDL_Color*>(static_cast<Uint8*>(buffer)+y*pitch);
        const float v=(y+.5f)/height;
        const float band=std::max(0.f,1-std::abs(v-.43f)*2.3f);
        const float haze=sky.warmth*day*(1-v);
        for (int x=0;x<width;++x) {
            const int i=y*width+x;
            const auto& p=samples[i];
            const float shadow=std::min((horizon[i]-p.elevation)*.8f,1.f);
            const float u=(x+.5f)/width-.5f;
            float light;
            if (p.water) {
                // A broad, broken reflection on the sunward side of the water.
                const float crest=sparkle(u-reflection)*sunlight+sparkle(u+reflection)*moonlight;
                const float rough=.50f+.50f*(WaterSprites::hashCell(x/4,y)&255u)/255.f;
                light=band*band*rough*crest
                      -p.ambient*.17f-shadow*.35f*intensity;
            } else {
                const float slope=p.dx*cx+p.dy*cy;
                light=intensity*(slope*.48f-shadow*.32f)-.13f*p.ambient
                     +haze*(.08f+.55f*u*sky.west);
            }
            // Fade into the unbounded ocean rather than outlining the map texture.
            const float fade=std::clamp(std::min({.5f-std::abs(u),v,1-v})*8,0.f,1.f);
            const float edge=singleMap && !p.water ? 1.f : fade*fade*(3-2*fade);
            row[x]=light<0 ? shade : p.water ? glint : lit;
            row[x].a=Uint8(255*edge*std::min(std::abs(light),light<0?.58f:.40f));
        }
    });
}

void WorldLight::render(const SDL_FRect& dst,const SDL_FRect& screen) {
    if (lightmap && SDL_HasRectIntersectionFloat(&screen,&dst)) {
        // Reuse world-space light when panning, zooming and animating waves.
        if (!ready || std::abs(sky.cast.x-cached.cast.x)>.005f ||
            std::abs(sky.cast.y-cached.cast.y)>.002f || std::abs(sky.strength-cached.strength)>.005f ||
            std::abs(sky.warmth-cached.warmth)>.005f || std::abs(sky.night-cached.night)>.005f ||
            std::abs(sky.west-cached.west)>.005f)
            refresh();
        if (ready) drawVisible(renderer,lightmap.get(),dst,screen);
    }
    VillageLight::grade(renderer,sky);
}

void WorldLight::village(SDL_FPoint center,float zoom) const {
    if (!windows || sky.night<.01f) return;
    const float side=std::clamp(zoom*96.f,42.f,160.f);
    const SDL_FRect src{0,8,32,32},dst{center.x-side/2,center.y-side/2,side,side};
    SDL_SetTextureAlphaMod(windows.get(),Uint8(220*sky.night));
    SDL_RenderTexture(renderer,windows.get(),&src,&dst);
}
