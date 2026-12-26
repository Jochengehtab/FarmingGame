#include "sunrise.h"
#include "game/model/tile_model.h"
#include "game/view/terrain_art.h"
#include <SDL3_image/SDL_image.h>
#include <array>
#include <cmath>
#include <numbers>

namespace {
// Camera and sun in tile units. +Z points along the river, Y is elevation.
constexpr int width=960,height=540,horizon=208;
constexpr float focal=750, eye=5.1f, sunX=209, sunY=124;
constexpr float sunSlope=(horizon-sunY)/focal, sunSide=(sunX-width*.5f)/focal;
constexpr int originX=131,originZ=330;
constexpr SDL_Rect pine{0,136,32,56}, maple{32,141,36,51}, grass{72,169,25,8},
                   flowers{72,180,25,8}, rock{102,178,17,8}, reeds{127,171,13,6},
                   lantern{145,145,11,30}, spruce{175,136,37,56}, roses{222,173,20,11};

struct Light {
    float r,g,b;
    Light operator+(Light c) const {return {r+c.r,g+c.g,b+c.b};}
    Light operator*(float s) const {return {r*s,g*s,b*s};}
    Light operator*(Light c) const {return {r*c.r,g*c.g,b*c.b};}
    Uint32 rgba() const {
        const auto channel=[](float c){return Uint32(std::clamp(c,0.f,255.f)+.5f);};
        return (channel(r)<<24)|(channel(g)<<16)|(channel(b)<<8)|255u;
    }
};
constexpr Light sunlight{255,182,89};
float unit(float a){return std::clamp(a,0.f,1.f);}
float sq(float a){return a*a;}
Light mix(Light a,Light b,float f){return a*(1-f)+b*f;}
Light color(SDL_Color c){return {float(c.r),float(c.g),float(c.b)};}
float noise(int x,int y) {
    Uint32 h=Uint32(x)*0xd8163841u+Uint32(y)*0xcb1ab31fu;
    h=(h^(h>>16))*0x7feb352du;
    return float((h^(h>>15))&65535)/65535;
}

struct Sheet {
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> image{nullptr,SDL_DestroySurface};
    explicit Sheet(const char* path) {
        if (auto* src=IMG_Load(getAssetPath(path).c_str())) {
            image.reset(SDL_ConvertSurface(src,SDL_PIXELFORMAT_RGBA32));
            SDL_DestroySurface(src);
        }
    }
    SDL_Color at(int x,int y) const {
        if (!image || x<0 || y<0 || x>=image->w || y>=image->h) return {};
        const auto row=static_cast<const Uint8*>(image->pixels)+image->pitch*y;
        return {row[x*4],row[x*4+1],row[x*4+2],row[x*4+3]};
    }
};

Light sky(const Sheet& art,int x,int y) {
    const float h=unit(float(y)/horizon);
    const float d2=sq(x-sunX)+sq(y-sunY);
    auto c=mix({44,71,138},{252,156,132},unit(h*1.35f));
    c=mix(c,{255,211,149},unit((h-.42f)*2.1f));
    const auto cloud=art.at(x*512/width,100+(y-18)/3);
    if (y>=18 && y<123 && cloud.a) c=mix(c,color(cloud),.71f);
    const auto ridge=art.at(x*512/width,std::clamp(99+(y-horizon)/2,0,99));
    if (ridge.a) {
        c=mix(color(ridge),{255,171,132},.19f+unit((y-135)/90.f)*.21f);
    } else if (d2<sq(22)) c={380,337,245};
    c=mix(c,{142,125,155},unit((y-horizon+28)/30.f)*.83f);
    return c+sunlight*(.49f/(1+d2/1850)+.13f/(1+d2/25000));
}

float lane(float z) {
    return 6.7f-.35f*(17.4f-z)-.75f*std::sin((17.4f-z)*.47f);
}

struct Object {
    float x,z,size;
    SDL_Rect src;
    bool building=false;
};

// Build the sun visibility field once. Heights and the shoreline come from
// TileModel, so the two banks and the cast shadows use the same surface.
struct Valley {
    static constexpr int farZ=94, density=6, stride=144*density;
    struct Sample {float altitude=0,shadow=0,local=0; Light albedo{};};
    std::vector<Sample> map=std::vector<Sample>(stride*(farZ*density+1));
    std::vector<Object> objects;
    Sample& at(float x,float z) {
        return map[std::clamp(int(z*density+.5f),0,farZ*density)*stride+
                   std::clamp(int((72+x)*density+.5f),0,stride-1)];
    }
    Valley(const Sheet& art,const Sheet& town) {
        TileModel world({});
        for (int j=0;j<=farZ*density;++j) for (int i=0;i<stride;++i) {
            const float x=float(i)/density-72,z=float(j)/density;
            if (std::abs(x)>z*.66f+4) continue;
            const auto tile=TileModel::tileToWorld(originX+x,originZ+z);
            const auto biome=world.getBiomeAtWorld(tile.x,tile.y);
            const auto h=world.getElevationAtWorld(tile.x,tile.y);
            if (TileModel::isWaterBiome(biome) || h<.22f) continue;
            auto& p=map[j*stride+i];
            p.altitude=.08f*unit((h-.22f)*1.6f)+h*.036f;
            const auto soil=TerrainArt::terraces[int(biome)-int(Biome::SAND)][std::clamp(int(h/14),0,4)];
            p.albedo=mix(color(soil),{199,139,84},unit(1.25f-h*.25f))*(.85f+.3f*noise(i,j));
            if (z<18 && x>1) {
                const float path=unit((.77f-std::abs(x-lane(z)))*4+.4f*noise(i,j));
                const auto cobble=art.at(162+i%16,145+j%16);
                p.albedo=mix(p.albedo,color(cobble)+Light{30,56,30},path);
            }
        }
        // The hall, workshop and lookout share the game's village atlas.
        objects={{6.7f,17.4f,4.35f,{0,112,64,56},true},
                 {11.35f,22.f,4.35f,{192,112,64,56},true},
                 {5.8f,23.f,3.3f,{64,0,64,56},true},
                 {-6.4f,10.9f,4.f,spruce},{-6.4f,12.9f,3.4f,spruce},
                 {6.1f,10.f,3.7f,pine},{6.7f,12.3f,2.4f,maple},{4.2f,20.2f,2.4f,pine},
                 {11.f,19.5f,2.7f,pine},{11.7f,20.5f,2.f,pine},{2.5f,25.f,3.2f,maple},
                 {lane(12)-.9f,12,1.35f,lantern},{lane(15)+.85f,15,1.35f,lantern},
                 {lane(12)+1.f,12,.44f,roses},{lane(13)-1.12f,13,.29f,roses}};
        for (int z=9;z<farZ;++z) for (int x=-64;x<=64;++x) {
            const float u=x+noise(x,z),v=z+noise(z,x);
            if (std::abs(u)>.66f*v || !at(u,v).altitude) continue;
            const float a=noise(x+11,z-8),b=noise(x-19,z-17);
            const auto biome=world.getBiome(int(originX+u+.5f),int(originZ+v+.5f));
            if (v<18 && std::abs(u-lane(v))<.8f) continue;
            const bool grove=v>34 || u<0 || u>14;
            if (grove && v>13 && a<(biome==Biome::FOREST?.38f:.17f) && at(u,v).altitude>.18f) {
                const bool copper=noise(x,z-3)<.062f;
                objects.push_back({u,v,1.3f+b*2.7f,copper?maple:u<0?spruce:pine});
            } else if (z<32) {
                objects.push_back({u,v,.13f+.21f*b,a<.14f?rock:a<.35f?flowers:a<.65f?grass:reeds});
            }
        }
        for (const auto& obj:objects) {
            if (obj.size<1) continue;
            const auto& sheet=obj.building?town:art;
            const auto& s=obj.src;
            if (s.x==lantern.x || obj.building) {
                // Inverse-square falloff from lanterns and the lit doorway.
                for (int j=-18;j<=18;++j) for (int i=-18;i<=18;++i) {
                    const float dx=float(i)/density,dz=float(j)/density;
                    auto& p=at(obj.x+dx,obj.z+dz);
                    const float dy=p.altitude-at(obj.x,obj.z).altitude-.8f;
                    p.local+=std::max(0.f,1/(sq(dx)+sq(dz)+sq(dy)+.15f)-.10f);
                }
            }
            // Project the exact sprite silhouette away from the rising sun.
            for (float dz=0;dz<obj.size/sunSlope && dz<obj.z;dz+=1.f/density) {
                const float z=obj.z-dz;
                const float mid=obj.x-dz*sunSide;
                const float span=obj.size*s.w/s.h;
                for (float x=mid-span*.5f;x<mid+span*.5f;x+=1.f/density) {
                    auto& p=at(x,z);
                    const auto h=p.altitude+dz*sunSlope-at(obj.x,obj.z).altitude;
                    if (h>=0 && h<obj.size && sheet.at(s.x+int(((x-mid)/span+.5f)*s.w),
                                                        s.y+s.h-1-int(h/obj.size*s.h)).a)
                        p.shadow=std::max(p.shadow,1-.029f*dz);
                }
            }
        }
    }
};

struct Pixel {
    Light light{};
    float depth=1000;
    bool water=false;
};

Light haze(Light lit,float x,float z) {
    const float mist=unit((z-13)*.017f);
    const float warm=1/(1+sq((x-sunX)/177));
    return mix(lit,mix({110,100,152},{255,171,111},warm),mist)+sunlight*(warm*.09f);
}

// Reflect the same depth-tested geometry across the river plane. There is
// no separate painted reflection and no need to render the world per frame.
std::vector<Pixel> panorama() {
    Sheet art("assets/sunrise.png"), town("assets/village_levels.png");
    Valley valley(art,town);
    std::vector<Pixel> view(width*height);
    for (int x=0;x<width;++x) {
        const int distant=horizon+int(eye*focal/Valley::farZ);
        for (int y=0;y<height;++y) {
            const bool water=y>distant;
            auto c=sky(art,x,water ? std::max(0,2*horizon-y):y);
            if (!water) c=mix(c,haze({},float(x),Valley::farZ),unit((y-horizon+24)/42.f));
            view[y*width+x]={c,1000,water};
        }
    }
    // Scan front to back. Only shade terrain that contributes to a new
    // screen row or to a previously visible stretch of water.
    std::array<int,width> edge{}, surface{};
    edge.fill(height);
    surface.fill(height);
    for (int j=8*Valley::density;j<=Valley::farZ*Valley::density;++j) {
        const float z=float(j)/Valley::density, scale=focal/z;
        const int plane=horizon+int(eye*scale);
        for (int x=0;x<width;++x) {
            const float u=(x-width*.5f)/scale;
            const auto& p=valley.at(u,z);
            const int top=horizon+int((eye-p.altitude)*scale);
            const int bottom=std::min(edge[x],plane+1);
            if (top<edge[x]) {
                if (!p.altitude) surface[x]=top;
                edge[x]=top;
            }
            const int reflected=std::min(height-1,2*plane-top);
            if (!p.altitude || (top>=bottom && reflected<surface[x])) continue;
            constexpr float d=1.f/Valley::density;
            const auto& east=valley.at(u+d,z);
            const auto& west=valley.at(u-d,z);
            const auto& north=valley.at(u,z+d);
            const auto& south=valley.at(u,z-d);
            const float dx=(east.altitude-west.altitude)/(2*d);
            const float dz=(north.altitude-south.altitude)/(2*d);
            const float diffuse=unit((sunSlope-dx*sunSide-dz)*3.3f/std::sqrt(1+dx*dx+dz*dz));
            float shadow=(p.shadow*4+east.shadow+west.shadow+north.shadow+south.shadow)/8;
            for (float r=.5f;r<12;r+=.5f)
                shadow=std::max(shadow,unit(6*(valley.at(u+sunSide*r,z+r).altitude-p.altitude-r*sunSlope)));
            const Light light=Light{.42f,.49f,.65f}+Light{2.3f,1.37f,.55f}*(diffuse*(1-shadow));
            const auto lit=haze(p.albedo*light+Light{160,77,20}*p.local,float(x),z);
            for (int y=top;y<bottom;++y) view[y*width+x]={lit,z,false};
            for (int y=std::max(plane+1,surface[x]);y<=reflected;++y) {
                auto& out=view[y*width+x];
                if (out.water && z<out.depth) out={lit,z,true};
            }
        }
    }

    for (const auto& obj:valley.objects) {
        const auto& sheet=obj.building?town:art;
        const auto& src=obj.src;
        const float scale=focal/obj.z;
        const int h=std::max(1,int(scale*obj.size)), w=std::max(1,h*src.w/src.h);
        const int left=int(width*.5f+scale*obj.x)-w/2;
        const int foot=horizon+int(scale*(eye-valley.at(obj.x,obj.z).altitude));
        const int plane=horizon+int(scale*eye);
        if (left>=width || left+w<=0 || foot-h>=height) continue;
        const float direction=left+w*.5f>sunX ? -1.f : 1.f;
        for (int y=0;y<h;++y) for (int x=std::max(0,-left);x<w && x+left<width;++x) {
            const int sx=src.x+x*src.w/w, sy=src.y+y*src.h/h;
            const auto sample=sheet.at(sx,sy);
            if (!sample.a) continue;
            const int px=x+left,py=foot-h+y;
            const float toward=unit(.5f+direction*(float(x)/w-.5f));
            const float rim=sheet.at(sx+int(direction),sy-1).a ? 0.f:1.f;
            const auto warm=unit((sample.r-sample.b)*.008f);
            const float sunlit=(.26f*toward+.26f*rim)*(1-.55f*y/h);
            auto lit=color(sample)*(Light{.75f,.68f,.85f}+Light{1.35f,.83f,.3f}*sunlit);
            lit=lit+sunlight*(sunlit*(.32f+rim*toward)+warm*warm*.23f);
            if (obj.building && sample.r>234 && sample.g>157 && sample.b<148) lit=lit+sunlight*.47f;
            if (src.x==lantern.x && sample.g>120 && sy>=154 && sy<=161) lit=lit+sunlight*1.55f;
            lit=haze(lit,float(px),obj.z);
            for (int line:{py,2*plane-py}) {
                if (line<0 || line>=height) continue;
                auto& out=view[line*width+px];
                if (obj.z<=out.depth+.25f) out={lit,obj.z,line!=py};
            }
        }
    }
    return view;
}

// Separable running box kernel. A short diffusion pass on highlights adds
// bloom to sunlit ridges and windows while leaving the menu itself crisp.
void soften(std::vector<Light>& input,int radius) {
    std::vector<Light> tmp(input.size());
    const auto pass=[&](int count,int lines,int stride,int step) {
        for (int line=0;line<lines;++line) {
            const auto sample=[&](int i){return input[line*step+std::clamp(i,0,count-1)*stride];};
            Light sum{};
            for (int i=-radius;i<=radius;++i) sum=sum+sample(i);
            for (int i=0;i<count;++i) {
                tmp[line*step+i*stride]=sum*(1.f/(2*radius+1));
                sum=sum+sample(i+radius+1)+sample(i-radius)*-1;
            }
        }
        tmp.swap(input);
    };
    pass(width,height,1,width);
    pass(height,width,width,1);
}
}

Sunrise::Sunrise(SDL_Renderer* renderer) {
    texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,width,height));
    if (!texture) return;
    SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_LINEAR);
    auto view=panorama();
    std::vector<Light> frame(view.size()), glow(view.size());
    for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
        const int i=y*width+x;
        const auto& p=view[i];
        auto c=p.light;
        if (p.water) {
            const float distance=unit((y-horizon)/335.f);
            c=mix(c*Light{.96f,.83f,.88f},{13,71,94},.11f+.68f*distance);
            c=mix(c,{147,126,150},unit(1.15f-distance*7));
            const float glint=unit((distance-.14f)*7)/(1+sq((x-sunX)/(19+distance*72)));
            river.push_back({x,y,glint});
        }
        const float vignette=sq((x-width*.5f)/width)+sq((y-height*.48f)/height);
        // Accumulate light through openings in the treeline, fading the
        // shafts at the water's edge and on objects close to the camera.
        if (y>horizon-35 && !p.water && p.depth>12 && x<width/2) {
            float clear=0;
            for (int step=1;step<=20;++step) {
                const float f=step*.024f;
                const auto& q=view[int(y+(sunY-y)*f)*width+int(x+(sunX-x)*f)];
                clear+=unit((q.depth-23)/55);
            }
            c=c+sunlight*(clear*.0105f*unit((y-horizon+35)/83.f)*unit((p.depth-12)/12)/
                          (1+sq((x-sunX)/137)+sq((y-horizon)/143.f)));
        }
        frame[i]=c*(1-.85f*vignette);
        glow[i]=c*unit((c.r+c.g-328)/240);
    }
    soften(glow,9);
    soften(glow,9);
    for (size_t i=0;i<view.size();++i) frame[i]=frame[i]+glow[i]*.23f;
    soften(frame,1);
    pixels.resize(view.size());
    reflection.resize(view.size());
    for (size_t i=0;i<view.size();++i) {
        pixels[i]=frame[i].rgba();
        if (view[i].water) reflection[i]=pixels[i];
    }
}

void Sunrise::render(SDL_Renderer* renderer,int w,int h,double time,GameSettings::Quality quality) {
    if (!texture || w<=0 || h<=0) return;
    const bool still=quality==GameSettings::Economy;
    // The two wave trains meet again every twelve seconds.
    const int tick=still ? 0 : int(std::fmod(time,12)*24);
    const int frame=quality==GameSettings::Balanced ? tick-tick%2 : tick;
    if (frame!=lastFrame) {
        static const auto waves=[] {
            std::array<float,1024> table{};
            for (int i=0;i<1024;++i) table[i]=std::sin(i*std::numbers::pi_v<float>/512);
            return table;
        }();
        const int a=frame*1024/96,b=frame*1024/72;
        for (const auto& p:river) {
            const int i=p.y*width+p.x;
            const int phase=int(noise(0,p.y)*1024);
            const float wave=waves[(p.x*5+phase+a)&1023]+.52f*waves[(p.y*148+p.x*13-b)&1023];
            const int row=std::clamp(p.y+int(wave*(p.y-horizon)*.029f),horizon,height-1);
            const auto mirror=reflection[row*width+p.x];
            const auto c=mirror ? mirror : reflection[i];
            const float glitter=p.glint*unit((wave-.71f)*1.8f);
            const Light water{float(c>>24),float((c>>16)&255),float((c>>8)&255)};
            pixels[i]=(water+sunlight*(glitter*1.24f+.026f*wave)).rgba();
        }
        if (SDL_UpdateTexture(texture.get(),nullptr,pixels.data(),width*sizeof(Uint32))) lastFrame=frame;
    }
    const float k=std::max(float(w)/width,float(h)/height)*1.045f;
    const float drift=still?0.f:float(std::sin(time*.096));
    // Keep the sun above the river in portrait and on narrow tablets.
    const float visible=w/k;
    const float centre=std::min(width*.5f,sunX+visible*unit((visible-185)/1010));
    const SDL_FRect bounds{w*.5f-k*centre+drift*16*k,(h-height*k)*.5f,width*k,height*k};
    SDL_RenderTexture(renderer,texture.get(),nullptr,&bounds);
}
