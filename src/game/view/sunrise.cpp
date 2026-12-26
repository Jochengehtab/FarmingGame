#include "sunrise.h"
#include "engine/view/roster_timing.h"
#include "game/view/village_levels_art.h"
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

// Read the same native cells used by the village renderer. Keep just the
// selected texels, not the full building and character animation sheets.
struct Sprite {
    int w=0,h=0;
    std::vector<SDL_Color> pixels;
    SDL_Color at(int x,int y) const {
        if (x<0 || y<0 || x>=w || y>=h) return {};
        return pixels[y*w+x];
    }
    void read(SDL_Surface* sheet,SDL_Rect src) {
        if (!sheet || src.x<0 || src.y<0 || src.x+src.w>sheet->w || src.y+src.h>sheet->h) {
            SDL_Log("Missing menu sprite at %d,%d",src.x,src.y);
            return;
        }
        w=src.w;
        h=src.h;
        pixels.resize(w*h);
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            auto& c=pixels[y*w+x];
            SDL_ReadSurfacePixel(sheet,src.x+x,src.y+y,&c.r,&c.g,&c.b,&c.a);
        }
    }
    template<std::size_t N>
    void read(const std::array<std::string_view,N>& shape) {
        w=int(shape.front().size());
        h=int(N);
        for (const auto& row:shape) for (char p:row)
            pixels.push_back(p=='.' ? SDL_Color{} : TerrainArt::paint(p,false));
    }
};

struct Scenery {
    Sprite peaks,hall,tower,barracks,hero,flowers,stone;
    std::array<Sprite,6> trees;

    Scenery() {
        using C=StrategyCampaign;
        const auto load=[](const char* path) {
            return std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>{
                IMG_Load(getAssetPath(path).c_str()),SDL_DestroySurface};
        };
        peaks.read(load("assets/sunrise.png").get(),{0,0,512,136});
        {
            auto sheet=load("assets/village_motion.png");
            const auto building=[&](Sprite& sprite,C::Kind kind,int rank) {
                const auto cell=VillageLevelsArt::source(kind,false,rank);
                sprite.read(sheet.get(),{int(cell.x),int(cell.y),int(cell.w),int(cell.h)});
            };
            building(hall,C::Hall,10);
            building(tower,C::Tower,6);
            building(barracks,C::Workshop,8);
        }
        auto forest=load("assets/village_trees.png");
        for (int i=0;i<6;++i) trees[i].read(forest.get(),{i*24,0,24,24});
        constexpr auto idle=RosterSprites::levelSheet(RosterSprites::hero,1400).clips[0];
        // The attack-side padding is empty in this idle pose.
        hero.read(load("assets/roster_hero_1.png").get(),{0,idle.top,2*idle.pivotX,idle.height});
        flowers.read(TerrainArt::flowers);
        stone.read(TerrainArt::stone);
    }
};

Light sky(const Sprite& art,int x,int y) {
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
    return 6.7f-.35f*(17.4f-z)-.75f*std::sin(std::max(0.f,17.4f-z)*.47f);
}

struct Object {
    float x,z,size;
    const Sprite* sprite;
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
    explicit Valley(const Scenery& art) {
        TileModel world({});
        for (int j=0;j<=farZ*density;++j) for (int i=0;i<stride;++i) {
            const float x=float(i)/density-72,z=float(j)/density;
            if (std::abs(x)>z*.66f+4) continue;
            const auto tile=TileModel::tileToWorld(originX+x,originZ+z);
            const auto biome=world.getBiomeAtWorld(tile.x,tile.y);
            if (TileModel::isWaterBiome(biome)) continue;
            float h=world.getElevationAtWorld(tile.x,tile.y);
            // Filter sub-tile steps at the shoreline before projecting the bank.
            if (h<1.6f) {
                for (auto offset : {SDL_FPoint{.5f,0},SDL_FPoint{-.5f,0},SDL_FPoint{0,.5f},SDL_FPoint{0,-.5f}}) {
                    const auto p=TileModel::tileToWorld(originX+x+offset.x,originZ+z+offset.y);
                    h+=std::min(1.6f,world.getElevationAtWorld(p.x,p.y));
                }
                h/=5;
            }
            if (h<.22f) continue;
            auto& p=map[j*stride+i];
            p.altitude=.08f*unit((h-.22f)*1.6f)+h*.036f;
            const int band=std::clamp(int(h/14),0,4);
            p.albedo=mix(color(TerrainArt::terraces[int(biome)-int(Biome::SAND)][band]),
                         color(TerrainArt::terraces[0][band]),unit(1.25f-h*.25f));
            if (z<20.25f && x>1) {
                const float path=unit((.77f-std::abs(x-lane(z)))*4+.4f*noise(i,j));
                const auto dirt=TerrainArt::terraces[int(Biome::DIRT)-int(Biome::SAND)][band];
                p.albedo=mix(p.albedo,color(dirt),path);
            }
            p.albedo=p.albedo*((.92f+.16f*noise(i,j))*TerrainArt::grain(i,j)/255.f);
        }
        const auto& tree=art.trees;
        objects={{lane(20.25f),20.25f,4.75f,&art.hall,true},
                 {11.6f,22.f,4.15f,&art.tower,true},
                 {5.4f,23.f,3.55f,&art.barracks,true},
                 {-9.55f,15.7f,3.45f,&tree[0]},{-9.15f,17.75f,2.7f,&tree[3]},
                 {6.6f,10.f,3.7f,&tree[0]},{6.7f,12.3f,2.4f,&tree[5]},{4.2f,20.2f,2.4f,&tree[0]},
                 {11.f,19.5f,2.7f,&tree[3]},{11.7f,20.5f,2.f,&tree[0]},{2.5f,25.f,3.2f,&tree[1]},
                 {lane(13.5f),13.5f,2.05f,&art.hero},
                 {lane(12)+1.f,12,.44f,&art.flowers},{lane(13)-1.12f,13,.29f,&art.flowers}};
        for (int z=9;z<farZ;++z) for (int x=-64;x<=64;++x) {
            const float u=x+noise(x,z),v=z+noise(z,x);
            if (std::abs(u)>.66f*v || !at(u,v).altitude) continue;
            const float a=noise(x+11,z-8),b=noise(x-19,z-17);
            const auto biome=world.getBiome(int(originX+u+.5f),int(originZ+v+.5f));
            if (v<20.25f && std::abs(u-lane(v))<.8f) continue;
            const bool grove=v>34 || u<0 || u>14;
            if (grove && v>13 && a<(biome==Biome::FOREST?.38f:.17f) && at(u,v).altitude>.18f) {
                const int species=a<.06f ? 5 : b<.18f ? 2 : b<.4f ? 4 : b<.55f ? 3 : 0;
                objects.push_back({u,v,1.3f+b*2.7f,&tree[species]});
            } else if (z<32 && a<.35f && at(u,v).altitude>.1f) {
                objects.push_back({u,v,.13f+.21f*b,a<.14f ? &art.stone : &art.flowers});
            }
        }
        std::erase_if(objects,[&](const Object& obj) { return !at(obj.x,obj.z).altitude; });
        for (const auto& obj:objects) {
            const auto& s=*obj.sprite;
            if (obj.size<1 || !s.h) continue;
            if (obj.building) {
                // Inverse-square falloff from the lit doorways.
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
                    if (h>=0 && h<obj.size && s.at(int(((x-mid)/span+.5f)*s.w),s.h-1-int(h/obj.size*s.h)).a)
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
    const Scenery art;
    Valley valley(art);
    std::vector<Pixel> view(width*height);
    for (int x=0;x<width;++x) {
        const int distant=horizon+int(eye*focal/Valley::farZ);
        for (int y=0;y<height;++y) {
            const bool water=y>distant;
            auto c=sky(art.peaks,x,water ? std::max(0,2*horizon-y):y);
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
            // Close the entire span up to the preceding depth sample. Near
            // the camera two adjacent samples can be several rows apart.
            const int bottom=edge[x];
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
        const auto& src=*obj.sprite;
        if (!src.h) continue;
        const float scale=focal/obj.z;
        const int h=std::max(1,int(scale*obj.size)), w=std::max(1,h*src.w/src.h);
        const int left=int(width*.5f+scale*obj.x)-w/2;
        const int foot=horizon+int(scale*(eye-valley.at(obj.x,obj.z).altitude));
        const int plane=horizon+int(scale*eye);
        if (left>=width || left+w<=0 || foot-h>=height) continue;
        const float direction=left+w*.5f>sunX ? -1.f : 1.f;
        for (int y=0;y<h;++y) for (int x=std::max(0,-left);x<w && x+left<width;++x) {
            const int sx=x*src.w/w, sy=y*src.h/h;
            const auto sample=src.at(sx,sy);
            if (!sample.a) continue;
            const int px=x+left,py=foot-h+y;
            const float toward=unit(.5f+direction*(float(x)/w-.5f));
            const float rim=src.at(sx+int(direction),sy-1).a ? 0.f:1.f;
            const auto warm=unit((sample.r-sample.b)*.008f);
            const float sunlit=(.26f*toward+.26f*rim)*(1-.55f*y/h);
            auto lit=color(sample)*(Light{.75f,.68f,.85f}+Light{1.35f,.83f,.3f}*sunlit);
            lit=lit+sunlight*(sunlit*(.32f+rim*toward)+warm*warm*.23f);
            if (obj.building && sample.r>234 && sample.g>157 && sample.b<148) lit=lit+sunlight*.47f;
            lit=haze(lit,float(px),obj.z);
            for (int line:{py,2*plane-py}) {
                if (line<0 || line>=height) continue;
                auto& out=view[line*width+px];
                // Reflections may only replace visible water, never dry land
                // or an object already drawn on the opposite bank.
                if (line!=py && !out.water) continue;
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
    const auto& riverArt=WaterSurface::pattern(WaterSurface::Style::River);
    for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
        const int i=y*width+x;
        const auto& p=view[i];
        auto c=p.light;
        if (p.water) {
            const float distance=unit((y-horizon)/335.f);
            const auto texel=riverArt[(y%WaterSurface::size)*WaterSurface::size+x%WaterSurface::size];
            const Light blue{float(texel>>24),float((texel>>16)&255),float((texel>>8)&255)};
            c=mix(c*Light{.96f,.83f,.88f},blue*Light{.72f,.73f,.64f},.11f+.68f*distance);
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
            const auto ripple=[&](int y) {
                const int phase=int(noise(0,y)*1024);
                return waves[(p.x*5+phase+a)&1023]+.52f*waves[(y*148+p.x*13-b)&1023];
            };
            const float wave=ripple(p.y);
            const auto shine=[](float v) { return unit((v-.71f)*1.8f); };
            const int row=std::clamp(p.y+int(wave*(p.y-horizon)*.029f),horizon,height-1);
            const auto mirror=reflection[row*width+p.x];
            const auto c=mirror ? mirror : reflection[i];
            const float glitter=p.glint*(.5f*shine(wave)+.25f*(shine(ripple(p.y-1))+shine(ripple(p.y+1))));
            const Light water{float(c>>24),float((c>>16)&255),float((c>>8)&255)};
            pixels[i]=(water+sunlight*(glitter*1.24f+.026f*wave)).rgba();
        }
        if (SDL_UpdateTexture(texture.get(),nullptr,pixels.data(),width*sizeof(Uint32))) lastFrame=frame;
    }
    const float k=std::max(float(w)/width,float(h)/height)*1.045f;
    const float drift=still?0.f:float(std::sin(time*.096));
    // Keep the sun above the river in portrait and on narrow tablets.
    const float visible=w/k;
    const float centre=std::min({width*.5f,sunX+visible*unit((visible-185)/1010),sunX+visible*.5f-45});
    // Very wide windows need a higher crop to keep the full solar disc.
    const float top=std::min((height-h/k)*.8f,sunY-31.f);
    const SDL_FRect bounds{w*.5f-k*centre+drift*16*k,-top*k,width*k,height*k};
    SDL_RenderTexture(renderer,texture.get(),nullptr,&bounds);
}
