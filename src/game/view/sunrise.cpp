#include "sunrise.h"
#include "game/model/figure_levels.h"
#include "sunrise_water.h"
#include "render_bands.h"
#include "village_shots.h"
#include "defeat_shot.h"
#include <deque>
#include "engine/view/roster_timing.h"
#include "engine/view/sprite_sequence.h"
#include "game/view/friendly_gestures.h"
#include "game/view/village_levels_art.h"
#include "game/model/tile_model.h"
#include "game/view/terrain_art.h"
#include <SDL3_image/SDL_image.h>
#include <array>
#include <cmath>
#include <numbers>
#include <random>

namespace {
// Camera and sun in tile units. +Z points along the river, Y is elevation.
constexpr int width=960,height=540,horizon=208;
constexpr float focal=750, eye=5.1f, menuSunX=209, menuSunY=124;
constexpr float menuSlope=(horizon-menuSunY)/focal, menuSide=(menuSunX-width*.5f)/focal;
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
// The menu uses the original sunrise. A village uses the exact light at
// impact, including the direction change from morning to evening.
struct Sun {
    float x=menuSunX,y=menuSunY,slope=menuSlope,side=menuSide;
    Daylight day{};
    bool live=false;
    Light beam=sunlight;
    explicit Sun(const VillageFilm* region=nullptr) {
        if (!region) return;
        live=true;
        day=region->light;
        const float sideOfSky=std::clamp(day.cast.x*1.6f,-1.f,1.f);
        x=width*(.5f-.31f*sideOfSky);
        y=42+91*day.warmth+18*day.night;
        slope=.13f+.63f*(1-day.warmth)*(1-.68f*day.night);
        side=(x-width*.5f)/focal;
        beam=mix(mix({255,238,188},sunlight,day.warmth),{132,184,255},day.night);
    }

    Light tint(Light c) const {
        return c*mix(mix({1.08f,1.12f,1.12f},{1.09f,.91f,.87f},day.warmth),
                     {.28f,.42f,.74f},day.night);
    }
};

using SunriseWater::noise;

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
};

auto load(const char* path) {
    return std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>{
        IMG_Load(getAssetPath(path).c_str()),SDL_DestroySurface};
}

constexpr int treeSide=TileModel::Tree::Medium;
constexpr int hallLevel=10;
constexpr int flagHeight=VillageLevelsArt::hallFlag(hallLevel,false,0).h;
constexpr int hallHeight=int(VillageLevelsArt::cells[StrategyCampaign::Hall].h);
constexpr float hallZ=20.25f, towerZ=22.f, pathZ=13.5f;

struct Scenery {
    Sprite peaks,hall,tower,barracks;
    std::array<Sprite,TerrainArt::GroundCover::count> plants;
    std::array<Sprite,12> trees;

    Scenery() {
        using C=StrategyCampaign;
        peaks.read(load("assets/sunrise.png").get(),{0,0,512,136});
        {
            auto sheet=load("assets/village_motion.png");
            const auto building=[&](Sprite& sprite,C::Kind kind,int rank) {
                const auto cell=VillageLevelsArt::source(kind,false,rank);
                sprite.read(sheet.get(),{int(cell.x),int(cell.y),int(cell.w),int(cell.h)});
            };
            building(hall,C::Hall,hallLevel);
            building(tower,C::Tower,6);
            building(barracks,C::Workshop,8);
        }
        auto forest=load("assets/village_trees.png");
        for (int i=0;i<12;++i) trees[i].read(forest.get(),{i%6*treeSide,i/6*treeSide,treeSide,treeSide});
        auto cover=load(TerrainArt::GroundCover::path);
        for (int i=0;i<TerrainArt::GroundCover::count;++i)
            plants[i].read(cover.get(),TerrainArt::GroundCover::source(i));
    }
};

Light sky(const Sprite& art,int x,int y,const Sun& sun) {
    const auto sunX=sun.x,sunY=sun.y;
    const float h=unit(float(y)/horizon);
    const float d2=sq(x-sunX)+sq(y-sunY);
    auto c=mix({44,71,138},{252,156,132},unit(h*1.35f));
    c=mix(c,{255,211,149},unit((h-.42f)*2.1f));
    if (sun.live) {
        c=mix(mix({51,112,185},{247,225,172},h),c,sun.day.warmth);
        c=mix(c,mix({12,18,53},{97,115,157},h),sun.day.night);
        if (sun.day.night>.6f && noise(x,y)>.998f && y<115)
            c=c+sun.beam*(sun.day.night*.6f);
    }
    const auto cloud=art.at(x*512/width,100+(y-18)/3);
    if (y>=18 && y<123 && cloud.a) c=mix(c,sun.live ? sun.tint(color(cloud)) : color(cloud),.71f);
    const auto ridge=art.at(x*512/width,std::clamp(99+(y-horizon)/2,0,99));
    if (ridge.a) {
        c=mix(color(ridge),{255,171,132},.19f+unit((y-135)/90.f)*.21f);
        if (sun.live) c=sun.tint(c);
    } else if (d2<sq(22-6*sun.day.night)) c=sun.live ? sun.beam*1.65f : Light{380,337,245};
    const Light fog{142,125,155};
    c=mix(c,sun.live ? sun.tint(fog) : fog,unit((y-horizon+28)/30.f)*.83f);
    return c+sun.beam*(.49f/(1+d2/1850)+.13f/(1+d2/25000));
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
    std::deque<Sprite> sites;
    static constexpr float spacing=1.72f;
    static SDL_FPoint project(SDL_FPoint p,SDL_FPoint hall) {
        return {(p.x-hall.x)*spacing*1.414214f/TILE_WIDTH,
                hallZ+(p.y-hall.y)*spacing*1.414214f/TILE_HEIGHT};
    }

    void populate(const Scenery& art,const VillageFilm& region) {
        using C=StrategyCampaign;
        const auto center=TileModel::worldToTile(region.hall.x,region.hall.y);
        const int radius=int(farZ/spacing);
        for (int y=int(center.y)-radius;y<=int(center.y)+radius;++y)
            for (int x=int(center.x)-radius;x<=int(center.x)+radius;++x) {
                if (x<0 || y<0 || x>=TILE_SIZE || y>=TILE_SIZE) continue;
                auto p=project(TileModel::tileToWorld(float(x),float(y)),region.hall);
                if (p.y<9 || p.y>=farZ || std::abs(p.x)>p.y*.69f+2) continue;
                if (const auto tree=region.terrain.tree(y*TILE_SIZE+x)) {
                    p=project(tree->foot,region.hall);
                    if (p.y>pathZ+.4f)
                        objects.push_back({p.x,p.y,2.1f+noise(x,y)*1.6f,&art.trees[tree->art]});
                } else if (p.y<38 && noise(x,y)<.22f && at(p.x,p.y).altitude>0) {
                    const auto biome=region.terrain.getBiome(x,y);
                    if (TileModel::isWaterBiome(biome)) continue;
                    const auto plant=TerrainArt::GroundCover::variant(biome,WaterSprites::hashCell(x,y));
                    objects.push_back({p.x,p.y,.32f,&art.plants[plant]});
                }
            }

        auto buildings=load("assets/village_motion.png"), depot=load("assets/village_depot.png");
        auto hut=load("assets/village_builder_hut.png"),walls=load("assets/village_walls.png");
        auto infirmary=load("assets/village_infirmary.png");
        for (const auto& building:region.sites) {
            const auto [foot,kind,level,enemy]=building;
            const auto p=project(foot,region.hall);
            if (p.y<pathZ || p.y>=farZ || std::abs(p.x)>.7f*p.y+4) continue;
            auto& src=sites.emplace_back();
            const int index=level-1;
            float size=3.65f;
            if (kind==C::Wall) {
                src.read(walls.get(),{64*(index%7),84*(index/7),64,84});
                size=2.2f;
            } else if (kind==C::Depot) src.read(depot.get(),{enemy?81:0,68*index,81,68});
            else if (kind==C::BuilderHut) src.read(hut.get(),{0,60*index,72,60});
            else if (kind==C::Infirmary) src.read(infirmary.get(),{0,68*index,80,68});
            else {
                const auto cell=VillageLevelsArt::source(kind,enemy,level);
                src.read(buildings.get(),{int(cell.x),int(cell.y),int(cell.w),int(cell.h)});
                size=kind==C::Hall ? 4.75f : kind==C::Tower ? 4.3f : 3.55f;
            }
            objects.push_back({p.x,p.y,size,&src,kind!=C::Wall});
        }
        if (region.grove) return;
        // The animated ruins are composited later, but light this ground.
        for (int j=-36;j<=36;++j) for (int i=-36;i<=36;++i) {
            const float distance=sq(i/36.f)+sq(j/36.f);
            at(float(i)/density,hallZ+float(j)/density).local+=1.45f*sq(unit(1-distance))/(1+distance*9);
        }
    }

    Valley(const Scenery& art,const VillageFilm* region,const Sun& sun) {
        // The title camera and hero are staged on the original hillside.
        // In-game cinematics always follow the active village's terrain.
        auto title=region ? nullptr : std::make_unique<TileModel>(Selection{.contourWater=true});
        auto& world=region ? region->terrain : *title;
        const auto sunSide=sun.side,sunSlope=sun.slope;
        for (int j=0;j<=farZ*density;++j) for (int i=0;i<stride;++i) {
            const float x=float(i)/density-72,z=float(j)/density;
            if (std::abs(x)>z*.66f+4) continue;
            const auto tile=region ? SDL_FPoint{region->hall.x+x*TILE_WIDTH/(spacing*1.414214f),
                region->hall.y+(z-hallZ)*TILE_HEIGHT/(spacing*1.414214f)}
                : TileModel::tileToWorld(originX+x,originZ+z);
            const auto biome=world.getBiomeAtWorld(tile.x,tile.y);
            if (TileModel::isWaterBiome(biome)) continue;
            float h=world.getElevationAtWorld(tile.x,tile.y);
            // Filter sub-tile steps at the shoreline before projecting the bank.
            if (!region && h<1.6f) {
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
            if (!region && z<20.25f && x>1) {
                const float path=unit((.77f-std::abs(x-lane(z)))*4+.4f*noise(i,j));
                const auto dirt=TerrainArt::terraces[int(Biome::DIRT)-int(Biome::SAND)][band];
                p.albedo=mix(p.albedo,color(dirt),path);
            }
            p.albedo=p.albedo*((.92f+.16f*noise(i,j))*TerrainArt::grain(i,j)/255.f);
        }
        if (region) populate(art,*region);
        else titleScenery(art,world);
        shade(sunSide,sunSlope);
    }

    void titleScenery(const Scenery& art,TileModel& world) {
        const auto& tree=art.trees;
        objects={{lane(hallZ),hallZ,4.75f,&art.hall,true},
                 {11.6f,towerZ,4.15f,&art.tower,true},
                 {5.4f,23.f,3.55f,&art.barracks,true},
                 {-9.55f,15.7f,3.45f,&tree[0]},{-9.15f,17.75f,2.7f,&tree[3]},
                 {6.6f,10.f,3.7f,&tree[0]},{6.7f,12.3f,2.4f,&tree[5]},{4.2f,20.2f,2.4f,&tree[0]},
                 {11.f,19.5f,2.7f,&tree[3]},{11.7f,20.5f,2.f,&tree[0]},{2.5f,25.f,3.2f,&tree[1]},
                 {lane(12)+1.f,12,.54f,&art.plants[10]},{lane(13)-1.12f,13,.44f,&art.plants[0]}};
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
            } else if (z<32 && a<.35f && at(u,v).altitude>.1f && !TileModel::isWaterBiome(biome)) {
                const auto plant=TerrainArt::GroundCover::variant(biome,WaterSprites::hashCell(x,z));
                objects.push_back({u,v,.22f+.25f*b,&art.plants[plant]});
            }
        }
        std::erase_if(objects,[&](const Object& obj) { return !at(obj.x,obj.z).altitude; });
    }

    void shade(float sunSide,float sunSlope) {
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

Light haze(Light lit,float x,float z,const Sun& sun) {
    const float mist=unit((z-13)*.017f);
    const float warm=1/(1+sq((x-sun.x)/177));
    if (sun.live) {
        const auto mistColor=mix(Light{147,168,205},Light{255,166,110},sun.day.warmth*warm);
        return mix(lit,sun.tint(mistColor),mist)+sun.beam*(warm*.09f*sun.day.strength);
    }
    return mix(lit,mix({110,100,152},{255,171,111},warm),mist)+sunlight*(warm*.09f);
}

// The menu uses a ten-second MCP loop. Store only its visible texels, since
// almost the entire sheet is transparent. The panorama supplies the skyline.
struct SummitSnow {
    static constexpr int tileW=192,tileH=96,columns=10,count=100;
    struct Sample { int x,y; Light tint; };
    std::array<std::vector<Sample>,count> cells;
    std::vector<std::pair<int,Uint32>> covered;
    std::array<int,width> crest{};

    void loadPeaks(const Sprite& peaks) {
        auto sheet=load("assets/sunrise_snow.png");
        if (!sheet || sheet->w!=columns*tileW || sheet->h!=count/columns*tileH) return;
        auto rgba=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>{
            SDL_ConvertSurface(sheet.get(),SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface};
        if (!rgba) return;
        for (int y=0;y<rgba->h;++y) {
            const auto* row=static_cast<const Uint8*>(rgba->pixels)+rgba->pitch*y;
            for (int x=0;x<rgba->w;++x) {
                const auto* p=row+x*4;
                if (p[3]) cells[y/tileH*columns+x/tileW].push_back(
                    {x%tileW,y%tileH,{float(p[0]),float(p[1]),float(p[2])}});
            }
        }
        for (int x=0;x<width;++x) {
            int y=0;
            while (y<100 && !peaks.at(x*512/width,y).a) ++y;
            crest[x]=horizon-2*(99-y);
        }
    }

    void draw(std::vector<Uint32>& pixels,double t) {
        // Undo overlapping flakes in reverse order, even after a time jump.
        while (!covered.empty()) {
            const auto [i,previous]=covered.back();
            pixels[i]=previous;
            covered.pop_back();
        }
        const double phase=std::fmod(t,10.)*10;
        const int frame=int(phase);
        const float blend=float(phase-frame);
        const int drift=int(std::round(VillageWind::travel(t)*4));
        for (int step=0;step<2;++step) {
            const float weight=step ? blend : 1-blend;
            if (weight<=0) continue;
            // Stagger adjacent tiles and move them together with the flags.
            for (int row=0;row<2;++row) for (int col=-1;col<=width/tileW;++col) {
                const int cell=(frame+step+17*col+37*row+count)%count;
                for (const auto& flake:cells[cell]) {
                    const int x=col*tileW+flake.x+drift, y=row*tileH+flake.y;
                    if (x<0 || x>=width) continue;
                    // Start just above each peak and vanish into the low mist.
                    const float opacity=weight*.57f*unit((y-crest[x]+26)/31.f)*unit((154-y)/54.f)
                        *unit((sq(x-menuSunX)+sq(y-menuSunY)-900)/5200);
                    if (opacity<=0) continue;
                    const int i=y*width+x;
                    const auto old=pixels[i];
                    covered.emplace_back(i,old);
                    pixels[i]=mix({float(old>>24),float((old>>16)&255),float((old>>8)&255)},
                                  flake.tint,opacity).rgba();
                }
            }
        }
    }
};

struct Stage {
    SummitSnow snow;
    float cameraHeight=eye;
    SDL_FPoint foot{};
    SDL_Rect hall{},brazier{};
    std::array<Sprite,12> fire;
    struct Branch { int index; Light delta; };
    std::array<std::vector<Branch>,2> breeze;
};

Light illuminate(const Sprite& src,int sx,int sy,float direction,int x,int y,int w,int h,int px,float z,bool building,const Sun& sun) {
    const auto sample=src.at(sx,sy);
    const float toward=unit(.5f+direction*(float(x)/w-.5f));
    const float rim=src.at(sx+int(direction),sy-1).a ? 0.f:1.f;
    const auto warm=unit((sample.r-sample.b)*.008f);
    const float sunlit=(.26f*toward+.26f*rim)*(1-.55f*y/h);
    auto lit=color(sample)*(Light{.75f,.68f,.85f}+Light{1.35f,.83f,.3f}*sunlit);
    lit=lit+sunlight*(sunlit*(.32f+rim*toward)+warm*warm*.23f);
    if (sun.live) {
        const float side=px<sun.x ? 1.f : -1.f;
        const float edge=src.at(sx+int(side*direction),sy-1).a ? 0.f : 1.f;
        const float direct=unit(.5f+side*(float(x)/w-.5f));
        lit=sun.tint(color(sample)*(.84f+.18f*direct));
        lit=lit+sun.beam*((.43f*edge+.09f)*direct*(1-.55f*y/h)*sun.day.strength+warm*warm*.12f);
        // Keep silhouettes legible in moonlight and let the boiler glow.
        if (z<=pathZ) {
            lit=lit+(color(sample)*Light{.36f,.31f,.18f}+sun.beam*(edge*.24f))*sun.day.night;
            if (sample.r>206 && sample.g>90 && sample.b<110) lit=lit+sunlight*(sun.day.night*.38f);
        }
    }
    if (building && sample.r>234 && sample.g>157 && sample.b<148) lit=lit+sunlight*(.47f+sun.day.night*.55f);
    return haze(lit,float(px),z,sun);
}

float exposure(int x,int y) {
    return 1-.85f*(sq((x-width*.5f)/width)+sq((y-height*.48f)/height));
}

// Reflect the same depth-tested geometry across the river plane. There is
// no separate painted reflection and no need to render the world per frame.
std::vector<Pixel> panorama(Stage& stage,const VillageFilm* region,const Sun& sun) {
    Scenery art;
    Valley valley(art,region,sun);
    const auto sunX=sun.x,sunSlope=sun.slope,sunSide=sun.side;
    const auto altitude=region ? valley.at(0,hallZ).altitude : 0.f;
    const float cameraHeight=eye+altitude;
    stage.cameraHeight=cameraHeight;
    if (region) stage.hall={width/2,horizon+int(eye*focal/hallZ),0,0};
    const float xPath=lane(pathZ);
    stage.foot={std::floor(width*.5f+focal*xPath/pathZ),
                std::floor(horizon+focal*(cameraHeight-valley.at(xPath,pathZ).altitude)/pathZ)};
    std::vector<Pixel> view(width*height);
    for (int x=0;x<width;++x) {
        const int distant=horizon+int(cameraHeight*focal/Valley::farZ);
        for (int y=0;y<height;++y) {
            const bool water=y>distant;
            auto c=sky(art.peaks,x,water ? std::max(0,2*horizon-y):y,sun);
            if (!water) c=mix(c,haze({},float(x),Valley::farZ,sun),unit((y-horizon+24)/42.f));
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
        const int plane=horizon+int(cameraHeight*scale);
        for (int x=0;x<width;++x) {
            const float u=(x-width*.5f)/scale;
            const auto& p=valley.at(u,z);
            const int top=horizon+int((cameraHeight-p.altitude)*scale);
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
            auto ground=p.albedo*light;
            if (region) ground=sun.tint(p.albedo*(.62f+.48f*diffuse*(1-shadow)*sun.day.strength));
            const auto lit=haze(ground+Light{160,77,20}*p.local,float(x),z,sun);
            for (int y=std::max(0,top);y<bottom;++y) view[y*width+x]={lit,z,false};
            for (int y=std::max(plane+1,surface[x]);y<=reflected;++y) {
                auto& out=view[y*width+x];
                if (out.water && z<out.depth) out={lit,z,true};
            }
        }
    }

    if (!region) {
        auto sheet=load("assets/sunrise_fire.png");
        if (sheet) for (int i=0;i<int(stage.fire.size());++i)
            stage.fire[i].read(sheet.get(),{i%4*24,i/4*26,24,26});
    }
    const auto place=[&](const Object& obj,std::vector<Pixel>& target) {
        const auto& src=*obj.sprite;
        if (!src.h) return;
        const float scale=focal/obj.z;
        const int h=std::max(1,int(scale*obj.size)), w=std::max(1,h*src.w/src.h);
        const int left=int(width*.5f+scale*obj.x)-w/2;
        const int foot=horizon+int(scale*(cameraHeight-valley.at(obj.x,obj.z).altitude));
        const int plane=horizon+int(scale*cameraHeight);
        if (left>=width || left+w<=0 || foot-h>=height) return;
        if (obj.sprite==&art.hall) stage.hall={left,foot-h,w,h};
        const bool fire=obj.sprite==&art.tower && stage.fire.front().w;
        if (fire) {
            // The new flame has three spare rows above the old sparks. Align
            // its last lit row with the lip of the original stone brazier.
            const int bottom=foot-h+(21*h+src.h-1)/src.h;
            const int span=(24*w+src.w/2)/src.w;
            stage.brazier={left+(w-span)/2,bottom-span,span,(26*h+src.h/2)/src.h};
        }
        const float direction=left+w*.5f>sunX ? -1.f : 1.f;
        for (int y=0;y<h;++y) for (int x=std::max(0,-left);x<w && x+left<width;++x) {
            const int sx=x*src.w/w, sy=y*src.h/h;
            // The wind strip includes the tops of the turrets. Leave the sky
            // behind it intact when the cloth folds back across the mast.
            if (obj.sprite==&art.hall && sy<flagHeight) continue;
            if (fire && sy<21) continue;
            if (!src.at(sx,sy).a) continue;
            const int px=x+left,py=foot-h+y;
            const auto lit=illuminate(src,sx,sy,region ? 1.f : direction,x,y,w,h,px,obj.z,obj.building,sun);
            for (int line:{py,2*plane-py}) {
                if (line<0 || line>=height) continue;
                auto& out=target[line*width+px];
                // Reflections may only replace visible water, never dry land
                // or an object already drawn on the opposite bank.
                if (line!=py && !out.water) continue;
                if (obj.z<=out.depth+.25f) out={lit,obj.z,line!=py};
            }
        }
    };
    // Project the two MCP branch poses using the same occlusion and light as
    // the still trees. Keep just the changed texels, not two extra panoramas.
    if (region) {
        for (const auto& obj:valley.objects) place(obj,view);
        return view;
    }
    stage.snow.loadPeaks(art.peaks);
    auto wind=load("assets/sunrise_wind.png");
    auto herbs=load(TerrainArt::GroundCover::path);
    auto ground=wind ? view : std::vector<Pixel>{};
    for (const auto& obj:valley.objects) place(obj,view);
    if (wind) for (int side=0;side<2;++side) {
        for (int i=0;i<6;++i) art.trees[i].read(wind.get(),{i*treeSide,side*treeSide,treeSide,treeSide});
        for (int i=0;i<TerrainArt::GroundCover::count;++i)
            art.plants[i].read(herbs.get(),TerrainArt::GroundCover::source(i,side ? 12 : 4));
        auto pose=side==0 ? ground : std::move(ground);
        for (const auto& obj:valley.objects) place(obj,pose);
        for (int i=0;i<width*height;++i) {
            if (view[i].water) continue;
            const auto delta=pose[i].light+view[i].light*(-1);
            if (delta.r || delta.g || delta.b)
                stage.breeze[side].push_back({i,delta*exposure(i%width,i/width)});
        }
    }
    return view;
}

// Separable running box kernel. A short diffusion pass on highlights adds
// bloom to sunlit ridges and windows while leaving the menu itself crisp.
void soften(std::vector<Light>& input,int radius,std::vector<Light>& tmp,int w=width,int h=height) {
    // Keep both passes of the live three-tap filter contiguous in memory.
    // The local sum and repeated edge samples match the full panorama.
    if (radius==1) {
        for (int y=0;y<h;++y) {
            const auto* row=input.data()+y*w;
            auto* out=tmp.data()+y*w;
            out[0]=(row[0]+row[0]+row[std::min(1,w-1)])*(1.f/3);
            for (int x=1;x<w-1;++x) out[x]=(row[x-1]+row[x]+row[x+1])*(1.f/3);
            if (w>1) out[w-1]=(row[w-2]+row[w-1]+row[w-1])*(1.f/3);
        }
        for (int y=0;y<h;++y) {
            const auto* above=tmp.data()+std::max(0,y-1)*w;
            const auto* row=tmp.data()+y*w;
            const auto* below=tmp.data()+std::min(h-1,y+1)*w;
            auto* out=input.data()+y*w;
            for (int x=0;x<w;++x) out[x]=(above[x]+row[x]+below[x])*(1.f/3);
        }
        return;
    }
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
    pass(w,h,1,w);
    pass(h,w,w,1);
}
// Preserve the pristine valley behind the moving sprites. Menu patches
// have two extra rows and columns for the two diffusion passes.
struct Patch {
    SDL_Rect box;
    std::vector<Light> base,work,tmp;
    std::vector<float> depth;

    Sun sun;
    Patch(SDL_Rect area,const std::vector<Pixel>& view,const std::vector<Light>& light) {
        const SDL_Rect screen{0,0,width,height};
        SDL_GetRectIntersection(&area,&screen,&box);
        base.resize(box.w*box.h);
        depth.resize(base.size());
        for (int y=0;y<box.h;++y) for (int x=0;x<box.w;++x) {
            const int i=y*box.w+x, j=(box.y+y)*width+box.x+x;
            base[i]=light[j];
            depth[i]=view[j].depth;
        }
    }

    void reset() { work=base; }

    void stamp(const Sprite& src,SDL_Rect dest,bool flip,bool roof=false,float depthOverride=0) {
        SDL_Rect area;
        if (!src.w || !SDL_GetRectIntersection(&box,&dest,&area)) return;
        const float z=depthOverride>0 ? depthOverride : roof ? hallZ : pathZ;
        for (int py=area.y;py<area.y+area.h;++py) {
            const int y=py-dest.y, sy=y*(roof ? hallHeight : src.h)/dest.h;
            if (sy>=src.h) break;
            for (int px=area.x;px<area.x+area.w;++px) {
                const int i=(py-box.y)*box.w+px-box.x;
                if (depth[i]+.25f<z) continue;
                const int x=px-dest.x, u=x*src.w/dest.w, sx=flip ? src.w-1-u : u;
                if (!src.at(sx,sy).a) continue;
                const float side=sun.live ? (flip ? -1.f : 1.f) : (flip ? 1.f : -1.f);
                const bool lit=roof || z==hallZ || (!sun.live && z==towerZ);
                work[i]=illuminate(src,sx,sy,side,x,y,dest.w,dest.h,px,z,lit,sun)*exposure(px,py);
            }
        }
    }

    void finish(std::vector<Uint32>& pixels) {
        if (!sun.live) {
            tmp.resize(work.size());
            soften(work,1,tmp,box.w,box.h);
            soften(work,1,tmp,box.w,box.h);
        }
        const int pad=sun.live ? 0 : 2;
        const int right=box.w-(box.x+box.w==width ? 0 : pad);
        const int bottom=box.h-(box.y+box.h==height ? 0 : pad);
        for (int y=pad;y<bottom;++y) for (int x=pad;x<right;++x)
            pixels[(box.y+y)*width+box.x+x]=work[y*box.w+x].rgba();
    }
};

struct Cel : Sprite {
    float pivotX=0,pivotY=0;

    void pose(SDL_Surface* sheet,SpriteSequence::Pose cell) {
        read(sheet,{cell.x,cell.y,cell.side,cell.side});
        pivotX=cell.side*.5f;
        pivotY=float(cell.baseline);
    }
};

struct Cycle {
    RosterSprites::Clip clip{};
    std::vector<Cel> frames;

    void read(SDL_Surface* sheet,RosterSprites::Clip source) {
        clip=source;
        frames.resize(clip.ends.size());
        for (int i=0;i<int(frames.size());++i) {
            auto& cel=frames[i];
            cel.read(sheet,{i%clip.columns*clip.width,clip.top+i/clip.columns*clip.height,clip.width,clip.height});
            cel.pivotX=float(clip.pivotX);
            cel.pivotY=float(clip.pivotY);
        }
    }

    const Cel& at(double seconds) const {
        return frames[clip.frame(float(std::fmod(seconds*1000,clip.duration())/clip.duration()))];
    }
};

// Relative foot positions from the Pixelart MCP visit scenes at 100 ms per key frame.
SDL_FPoint approach(float seconds) {
    struct Key { int frame; float x,y; };
    static constexpr Key walk[]{{0,162,-7},{6,134,-6},{12,107,-4},{18,79,-1},{24,52,0}};
    const auto sample=[&](std::span<const Key> path) {
        const float frame=seconds*10;
        for (size_t i=1;i<path.size();++i) {
            const auto a=path[i-1], b=path[i];
            if (frame<=b.frame) {
                const float f=unit((frame-a.frame)/(b.frame-a.frame));
                return SDL_FPoint{std::lerp(a.x,b.x,f),std::lerp(a.y,b.y,f)};
            }
        }
        return SDL_FPoint{path.back().x,path.back().y};
    };
    return sample(walk);
}
}

struct Sunrise::Animation {
    using Kind=FriendlyInteraction::Kind;
    static constexpr double travel=2.4, visit=2*travel+FriendlyInteraction::duration;
    Stage stage;
    Patch roof,path;
    struct Leaf { int index; Light rest,delta; };
    std::array<std::vector<Leaf>,2> leaves;
    int lastSide=-1;
    std::array<Sprite,24> flags;
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> clockSheet=load("assets/sunrise_clock.png");
    Sprite dial,hour;
    SDL_Time lastSecond=-1;
    int lastMinute=-1;
    std::array<Cycle,5> idle;
    Cel turn,walk[4][SpriteSequence::steps],friends[6][12];
    FriendlyGestures gestures;
    std::minstd_rand random;
    std::array<size_t,VillageRoster::home.size()> guests{1,2,3,4};
    size_t cursor=guests.size(),guest=0,gesture=0;
    Kind kind{};
    bool guestFirst=false;
    double start=0,arrival=0,lastTick=-1;
    std::array<float,12> firelight{};

    Animation(Stage s,const std::vector<Pixel>& view,const std::vector<Light>& light,unsigned seed)
        : stage(std::move(s)),
          roof({stage.hall.x-5,stage.hall.y-5,width,100},view,light),
          path({int(stage.foot.x)-95,int(stage.foot.y)-155,width,260},view,light),
          random(seed ? seed : unsigned(SDL_GetPerformanceCounter())) {
        for (size_t i=0;i<stage.fire.size();++i)
            for (auto c:stage.fire[i].pixels) firelight[i]+=c.g/64000.f;
        auto sheet=load("assets/village_wind.png");
        for (int i=0;i<int(flags.size());++i)
            flags[i].read(sheet.get(),VillageLevelsArt::hallFlag(hallLevel,false,i));
        static constexpr auto hero=RosterSprites::levelSheet(RosterSprites::hero,1400);
        sheet=load("assets/roster_hero_1.png");
        for (size_t i=0;i<idle.size();++i) idle[i].read(sheet.get(),hero.clips[i]);
        turn.pose(load("assets/roster_flower_1.png").get(),SpriteSequence::flower(0,1));
        sheet=load("assets/roster_camp_1.png");
        for (int role=0;role<4;++role) for (int i=0;i<SpriteSequence::steps;++i)
            walk[role][i].pose(sheet.get(),SpriteSequence::camp(role,i+1,2));
        sheet=load("assets/roster_friends_1.png");
        for (int slot=0;slot<6;++slot) for (int i=0;i<12;++i) {
            auto& cel=friends[slot][i];
            cel.pose(sheet.get(),SpriteSequence::friendPose(i,slot));
            if (slot==5) cel.pivotX=cel.pivotY=32.5f;
        }
        schedule();
    }

    // Only advance the random stream between visits. Each ally gets one
    // turn before the next shuffle, with no repeats across the boundary.
    void schedule() {
        if (cursor==guests.size()) {
            std::shuffle(guests.begin(),guests.end(),random);
            if (guests.front()==guest) std::swap(guests[0],guests[1]);
            cursor=0;
        }
        guest=guests[cursor++];
        kind=random()%2 ? Kind::Apple : Kind::Greeting;
        guestFirst=random()%2;
        const double pause=std::uniform_real_distribution<double>(1, start==0 ? 2.5 : 6)(random);
        arrival=start+idle[gesture].clip.duration()*.001+pause;
    }

    void paint(const Cel& cel,SDL_FPoint point={},bool flip=false,float size=1,bool shadow=true) {
        if (!cel.w || size<=0) return;
        static constexpr auto hero=RosterSprites::levelSheet(RosterSprites::hero,1400);
        constexpr float zoom=focal/pathZ*2.05f/hero.clips[0].height;
        const float k=zoom*size;
        const int ax=int(std::round(stage.foot.x+point.x*zoom)), ay=int(std::round(stage.foot.y+point.y*zoom));
        const int pivot=int(std::round((flip ? cel.w-cel.pivotX : cel.pivotX)*k));
        const SDL_Rect dest{ax-pivot,ay-int(std::round(cel.pivotY*k)),
                            int(std::round(cel.w*k)),int(std::round(cel.h*k))};
        if (shadow && ay>horizon) {
            // Trace the current silhouette back towards the sun on the ground.
            const auto& box=path.box;
            for (int y=ay;y<box.y+box.h;++y) {
                const float distance=float(y-ay)/(ay-horizon);
                const float scale=k*(1+distance);
                const int sy=int(cel.pivotY-1-distance*focal*menuSlope/scale);
                const int left=dest.x+int(distance*(ax-menuSunX-pivot));
                const int right=left+int(cel.w*scale);
                for (int x=std::max(left,box.x);x<std::min(box.x+box.w,right);++x) {
                    const int sx=int((x-left)/scale),i=(y-box.y)*box.w+x-box.x;
                    if (cel.at(flip ? cel.w-1-sx : sx,sy).a && path.depth[i]>=pathZ/(1+distance)-.5f)
                        path.work[i]=path.base[i]*(.66f+.48f*distance);
                }
            }
        }
        path.stamp(cel,dest,flip);
    }

    void encounter(double t) {
        constexpr double departure=travel+FriendlyInteraction::duration;
        const bool leaving=t>=departure, talking=t>=travel && !leaving;
        const float approachTime=float(leaving ? visit-t : t);
        auto p=approach(approachTime);
        if (talking) {
            const FriendlyInteraction::Pair pair{guestFirst ? guest : 0,guestFirst ? 0 : guest,kind,float(t-travel)};
            const SDL_FPoint hero{};
            gestures.animate(pair,guestFirst ? p : hero,guestFirst ? hero : p);
            paint(friends[0][gestures.figures[0].pose],{},true);
        } else if (approachTime<.3f) paint(idle[0].frames.front());
        else if (approachTime<.6f) paint(turn,{},true);
        else {
            const bool nod=!leaving && approachTime>=.8f && approachTime<1.f;
            paint(friends[0][nod ? FriendlyGestures::Dip : FriendlyGestures::Rest],{},true);
        }
        if (talking) paint(friends[guest][gestures.figures[guest].pose],p);
        else {
            const int step=int((leaving ? t-departure : t)*10)%SpriteSequence::steps;
            paint(walk[guest-1][step],p,leaving);
        }
        if (talking) for (const auto& mark:gestures.marks)
            paint(friends[5][mark.prop],mark.point,false,mark.size,false);
    }

    // Blur the wind once outside the two live patches. Inside them, apply the
    // raw changes before drawing the actors so leaves never show through them.
    void cacheWind(const std::vector<Light>& still,const std::vector<Pixel>& view,
                   std::vector<Light>& scratch,std::vector<Light>& tmp) {
        for (int side=0;side<2;++side) {
            std::fill(scratch.begin(),scratch.end(),Light{});
            for (const auto& branch:stage.breeze[side]) scratch[branch.index]=branch.delta;
            soften(scratch,1,tmp);
            soften(scratch,1,tmp);
            for (int i=0;i<width*height;++i) {
                const auto d=scratch[i];
                if ((d.r || d.g || d.b) && !view[i].water) leaves[side].push_back({i,still[i],d});
            }
            std::erase_if(stage.breeze[side],[&](const Stage::Branch& b) {
                const SDL_Point p{b.index%width,b.index/width};
                return !SDL_PointInRect(&p,&roof.box) && !SDL_PointInRect(&p,&path.box);
            });
        }
    }

    bool updateClock(int minute) {
        if (!clockSheet || !stage.hall.w) return false;
        if (minute<0) {
            SDL_Time now;
            SDL_DateTime local;
            if (!SDL_GetCurrentTime(&now) || now/SDL_NS_PER_SECOND==lastSecond) return false;
            if (!SDL_TimeToDateTime(now,&local,true)) return false;
            lastSecond=now/SDL_NS_PER_SECOND;
            minute=local.hour*60+local.minute;
        } else lastSecond=-1;
        minute%=12*60;
        if (minute==lastMinute) return false;
        lastMinute=minute;
        // First 60 cells include the face. The next 120 give the hour hand
        // a three-degree step, rounded to the closest sixth minute.
        const auto cell=[](int n) { return SDL_Rect{n%12*31,n/12*31,31,31}; };
        dial.read(clockSheet.get(),cell(minute%60));
        hour.read(clockSheet.get(),cell(60+(minute+3)/6%120));
        return true;
    }

    void weather(std::vector<Uint32>& pixels,double t) {
        stage.snow.draw(pixels,t);
        const int flag=VillageLevelsArt::flagFrame(t);
        // Poses 8..15 fold across the mast. Ease through the rest drawing
        // at the crossover, with each gust travelling across the hillside.
        const int side=flag>=12;
        const float strength=unit((std::abs(flag-11.5f)-.5f)/4);
        std::array<float,width> gust;
        const float phase=float(std::fmod(t,60.0))*std::numbers::pi_v<float>/30;
        for (int x=0;x<width;++x) {
            const float dx=(side ? -1.f : 1.f)*x;
            gust[x]=strength*(.43f+.20f*std::sin(phase*19-dx*.016f)+.10f*std::sin(phase*31-dx*.043f));
        }
        if (lastSide>=0 && lastSide!=side)
            for (const auto& leaf:leaves[lastSide]) pixels[leaf.index]=leaf.rest.rgba();
        lastSide=side;
        for (const auto& leaf:leaves[side])
            pixels[leaf.index]=(leaf.rest+leaf.delta*gust[leaf.index%width]).rgba();
        for (const auto& branch:stage.breeze[side]) {
            const SDL_Point p{branch.index%width,branch.index/width};
            auto& area=SDL_PointInRect(&p,&roof.box) ? roof : path;
            const int i=(p.y-area.box.y)*area.box.w+p.x-area.box.x;
            area.work[i]=area.base[i]+branch.delta*gust[p.x];
        }
        roof.stamp(flags[flag],stage.hall,false,true);
        // The centre of the brass bezel is (50,38) in the level 10 hall.
        const auto& hall=stage.hall;
        const SDL_Rect face{hall.x+50*hall.w/102-dial.w/2,hall.y+38*hall.h/hallHeight-dial.h/2,dial.w,dial.h};
        roof.stamp(dial,face,false,false,hallZ);
        roof.stamp(hour,face,false,false,hallZ);
        const auto& b=stage.brazier;
        if (!b.w) return;
        const int frame=int(std::fmod(t,1.08)/.09)%12;
        roof.stamp(stage.fire[frame],b,false,false,towerZ);
        // Light on the stone lip follows the actual amount of flame.
        const int cx=b.x+b.w/2,cy=b.y+b.h*2/3;
        for (int y=cy-30;y<=cy+30;++y) for (int x=cx-30;x<=cx+30;++x) {
            const SDL_Point p{x,y};
            if (!SDL_PointInRect(&p,&roof.box)) continue;
            const int i=(y-roof.box.y)*roof.box.w+x-roof.box.x;
            const float falloff=unit(1-(sq(float(x-cx))+sq(float(y-cy)))/900);
            if (roof.depth[i]>=towerZ-.25f)
                roof.work[i]=roof.work[i]+sunlight*(.26f*firelight[frame]*sq(falloff));
        }
    }

    bool draw(std::vector<Uint32>& pixels,double time,GameSettings::Quality quality,int minuteOfDay) {
        const int fps=quality==GameSettings::High ? 24 : quality==GameSettings::Balanced ? 16 : 10;
        const double t=std::floor(time*fps)/fps;
        if (!updateClock(minuteOfDay) && t==lastTick) return false;
        lastTick=t;
        roof.reset();
        path.reset();
        weather(pixels,t);
        roof.finish(pixels);
        while (t>=arrival+visit) {
            start=arrival+visit;
            gesture=(gesture+1)%idle.size();
            schedule();
        }
        const Cel* current=nullptr;
        if (t<arrival) {
            const double elapsed=t-start;
            const auto& cycle=idle[gesture];
            current=elapsed*1000<cycle.clip.duration() ? &cycle.at(elapsed) : &idle[0].frames.front();
        }
        if (current) paint(*current);
        else encounter(t-arrival);
        path.finish(pixels);
        return true;
    }
};

// The environment is built once. Actors, embers, reflections and the camera
// advance independently of village simulation and never touch save data.
struct Sunrise::Film {
    Patch stage;
    int ending,lastTick=-1;
    bool grove;
    float cameraHeight;
    int rippleFrame=0;
    std::vector<bool> water;
    std::array<Cel,12> gestures;
    std::array<Cel,6> steps;
    std::array<Cel,13> marshal;
    std::array<Cel,32> ruins;
    std::array<Cel,36> recovery;
    Cycle engine,stomp;
    Cel seed;

    Film(const VillageFilm& region,const Sun& sun,const std::vector<Pixel>& view,const std::vector<Light>& light,
         float eyeHeight)
        : stage({0,144,width,height-144},view,light),ending(region.ending),grove(region.grove),cameraHeight(eyeHeight) {
        water.reserve(stage.base.size());
        for (size_t i=0;i<stage.base.size();++i) water.push_back(view[i+stage.box.y*width].water);
        stage.sun=sun;
        const auto ranked=[](const char* name,int level) {
            const auto path=std::string("assets/roster_")+name+"_"+std::to_string(std::clamp(level,1,FigureLevels::maximum))+".png";
            return load(path.c_str());
        };
        auto sheet=ranked("friends",region.heroLevel);
        for (int i=0;i<12;++i) gestures[i].pose(sheet.get(),SpriteSequence::friendPose(i,0));
        seed.pose(sheet.get(),SpriteSequence::friendPose(FriendlyGestures::Light,5));
        seed.pivotX=seed.pivotY=32.5f;
        sheet=ranked("flower",region.heroLevel);
        for (int i=0;i<6;++i) steps[i].pose(sheet.get(),SpriteSequence::flower(i+1,2));
        if (ending==2) {
            const auto path="assets/village_wake_"+std::to_string(std::clamp(region.heroLevel,1,FigureLevels::maximum))+".png";
            sheet=load(path.c_str());
            for (int i=0;i<36;++i) {
                recovery[i].read(sheet.get(),{i%6*104,i/6*80,104,80});
                recovery[i].pivotX=64;
                recovery[i].pivotY=68;
            }
        }
        if (grove) return;
        sheet=load("assets/village_embers.png");
        for (int i=0;i<32;++i) {
            ruins[i].read(sheet.get(),{i%6*112,i/6*88,112,88});
            ruins[i].pivotX=56;
            ruins[i].pivotY=82;
        }
        if (ending==2) {
            sheet=ranked("brummfels",region.opponentLevel);
            static constexpr auto golem=RosterSprites::levelSheet(RosterSprites::brummfels,1000);
            engine.read(sheet.get(),golem.clips[0]);
            stomp.read(sheet.get(),golem.clips[5]);
        } else {
            sheet=ranked("camp",region.opponentLevel);
            for (int i=0;i<13;++i) marshal[i].pose(sheet.get(),SpriteSequence::camp(7,i,2));
        }
    }

    void glow(SDL_FPoint center,Light color,int radius) {
        const auto& box=stage.box;
        for (int y=std::max(box.y,int(center.y)-radius);y<std::min(box.y+box.h,int(center.y)+radius);++y)
            for (int x=std::max(0,int(center.x)-radius);x<std::min(width,int(center.x)+radius);++x) {
                auto& c=stage.work[(y-box.y)*box.w+x];
                const float d=sq((x-center.x)/radius)+sq((y-center.y)/radius);
                c=c+color*(unit(1-d)/(1+13*d));
            }
    }

    void pose(const Cel& cel,SDL_FPoint anchor,float scale,bool flip,float z=pathZ) {
        if (!cel.w) return;
        const int ax=int(std::round(anchor.x)),ay=int(std::round(anchor.y));
        const int pivot=int(std::round((flip ? cel.w-cel.pivotX : cel.pivotX)*scale));
        const SDL_Rect dest{ax-pivot,ay-int(std::round(cel.pivotY*scale)),
                            int(std::round(cel.w*scale)),int(std::round(cel.h*scale))};
        const auto& sun=stage.sun;
        if (z>1) for (int y=ay;y<height;++y) {
            const float distance=float(y-ay)/std::max(1,ay-horizon);
            const float k=scale*(1+distance);
            const int sy=int(cel.pivotY-1-distance*focal*sun.slope/k);
            if (sy<0) break;
            const int left=dest.x+int(distance*(ax-sun.x-pivot));
            for (int x=std::max(0,left);x<std::min(width,left+int(k*cel.w));++x) {
                const int sx=int((x-left)/k),i=(y-stage.box.y)*width+x;
                if (!water[i] && cel.at(flip ? cel.w-1-sx : sx,sy).a && stage.depth[i]>=z/(1+distance)-.5f)
                    stage.work[i]=stage.work[i]*(1-.47f*sun.day.strength*unit(1-distance));
            }
        }
        stage.stamp(cel,dest,flip,false,z);
        // Use the panorama's plane and depth buffer for the moving cast too.
        // Leave the light mote (screen space) and the near bank untouched.
        if (z<=1) return;
        const bool atSurface=ax>=0 && ax<width && ay>=stage.box.y && ay<height &&
                             water[(ay-stage.box.y)*width+ax];
        const int plane=atSurface ? ay : horizon+int(cameraHeight*focal/z);
        if (plane>=height) return;
        const auto& waves=WaterSurface::ripples()[rippleFrame];
        for (int y=plane+1;y<height && 2*plane-y>=dest.y;++y) {
            const int py=2*plane-y;
            if (py<stage.box.y || py>=dest.y+dest.h) continue;
            const auto wave=waves[(y/2)%64];
            const int shift=int(std::round(wave.shift*unit((y-plane)/30.f)));
            const int sy=(py-dest.y)*cel.h/dest.h;
            for (int x=std::max(0,dest.x);x<std::min(width,dest.x+dest.w);++x) {
                if (x+shift<0 || x+shift>=width) continue;
                const int target=(y-stage.box.y)*width+x+shift,source=(py-stage.box.y)*width+x;
                if (!water[target] || stage.depth[target]+.25f<z || stage.depth[source]+.25f<z) continue;
                const int u=(x-dest.x)*cel.w/dest.w;
                if (!cel.at(flip ? cel.w-1-u : u,sy).a) continue;
                stage.work[target]=mix(stage.work[target],stage.work[source]*Light{.81f,.94f,wave.blue},
                                       wave.opacity*.78f/(1+(y-plane)/120.f));
            }
        }
    }

    bool draw(std::vector<Uint32>& pixels,double seconds,GameSettings::Quality quality) {
        const int tick=int(seconds*(quality==GameSettings::Economy ? 10 : 20));
        if (tick==lastTick) return false;
        lastTick=tick;
        rippleFrame=quality==GameSettings::Economy ? 0 : int(std::fmod(seconds*5,8));
        stage.reset();
        const auto shot=VillageShots::at(ending,seconds);
        const float t=float(seconds);
        if (!grove) {
            pose(ruins[int(t/.12f)%32],{width*.5f,horizon+eye*focal/hallZ},1.66f,false,hallZ);
            glow({480,372},Light{205,76,15}*(.76f+.17f*std::sin(t*12)),108);
        }

        using G=FriendlyGestures;
        const auto walk=[](float x){return int(x/10)%6;};
        if (ending==2 && !grove) {
            const auto& cel=t<3.45f ? engine.at(t) : stomp.at(t-3.45f);
            pose(cel,shot.visitor,3.55f,true);
        } else if (ending!=2) {
            const bool leave=ending==3 && t>13.2f;
            int frame=0;
            if (ending==1) {
                if (t>5.6f && t<12.8f) frame=1+walk(shot.visitor.x);
            } else if (t<4.4f || leave) frame=1+walk(shot.visitor.x);
            else if (t<10.8f) {
                const float lift=unit(std::min((t-4.4f)/1.9f,(10.8f-t)/2.1f));
                frame=7+int(2.99f*lift);
            }
            pose(marshal[frame],shot.visitor,3.05f,ending==1 || leave);
        }

        G::Pose action=G::Rest;
        bool moving=false,faceRight=true;
        if (ending==1) {
            moving=(t>1.3f && t<3.6f) || (t>7.2f && t<12.f) || t>13.2f;
            if (t>=3.6f && t<7.2f)
                action=t<4.1f ? G::Dip : t<5.f ? G::Low : t<5.7f ? G::Cradle : t<6.45f ? G::Toss : G::Up;
            if (t>=12.f && t<=13.2f) { faceRight=false; action=G::Salute; }
        } else if (ending==2) {
            action=t<10.9f ? G::Low : t<11.5f ? G::Bow : t<12.3f ? G::Dip : t<13.2f ? G::Out : G::Up;
            moving=t>=13.6f;
        } else {
            action=t<7.f ? G::Low : t<8.f ? G::Bow : t<9.5f ? G::In : t<11.4f ? G::Cradle :
                   t<12.4f ? G::Offer : t<13.2f ? G::Salute : G::Rest;
            moving=t>=13.2f;
            faceRight=!moving;
        }
        if (ending==2 && t>=5.16f && t<12.5f) {
            // The fall ends at the same pose that opens the clearing.
            const float phase=grove ? (t-10.f)/2.5f : 1-(t-5.16f)/1.08f;
            pose(recovery[std::clamp(int(phase*36),0,35)],shot.hero,2.85f,true);
        } else pose(moving ? steps[walk(shot.hero.x)] : gestures[action],shot.hero,2.85f,faceRight);
        if (t>2.f || ending!=2) {
            const float pulse=.9f+.14f*std::sin(t*5);
            pose(seed,shot.light,1.8f*pulse,false,1);
            glow(shot.light,(ending==2 ? Light{83,214,255} : Light{255,176,77})*pulse,44);
        }
        stage.finish(pixels);
        return true;
    }

    // The final panorama is stationary. Filter each radius once and blend
    // adjacent levels at display refresh rate, keeping only two in memory.
    static constexpr int radii[]{1,2,4,8,14};
    struct FocusLayer {
        int radius=0;
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    } focusLayers[2];

    SDL_Texture* blurred(SDL_Renderer* renderer,const std::vector<Uint32>& pixels,int level) {
        auto& layer=focusLayers[level%2];
        const int radius=radii[level-1];
        if (layer.radius==radius) return layer.texture.get();
        if (!layer.texture) {
            layer.texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,width,height));
            if (!layer.texture) return nullptr;
            SDL_SetTextureScaleMode(layer.texture.get(),SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(layer.texture.get(),SDL_BLENDMODE_BLEND);
        }
        std::vector<Light> frame(pixels.size()),tmp(pixels.size());
        for (size_t i=0;i<pixels.size();++i) {
            const auto c=pixels[i];
            frame[i]={float(c>>24),float((c>>16)&255),float((c>>8)&255)};
        }
        soften(frame,radius,tmp);
        soften(frame,radius,tmp);
        void* data=nullptr;
        int pitch=0;
        if (!SDL_LockTexture(layer.texture.get(),nullptr,&data,&pitch)) return nullptr;
        for (int y=0;y<height;++y) {
            auto* row=reinterpret_cast<Uint32*>(static_cast<char*>(data)+y*pitch);
            for (int x=0;x<width;++x) row[x]=frame[y*width+x].rgba();
        }
        SDL_UnlockTexture(layer.texture.get());
        layer.radius=radius;
        return layer.texture.get();
    }

    SDL_FRect camera(double seconds) const {
        const auto shot=VillageShots::at(ending,seconds);
        const float w=width/shot.zoom,h=w*.5f;
        return {std::clamp(shot.focus.x-w*.5f,0.f,width-w),
                std::clamp(shot.focus.y-h*.5f,0.f,height-h),w,h};
    }
};

Sunrise::~Sunrise()=default;

Sunrise::Sunrise(SDL_Renderer* renderer,unsigned seed) : Sunrise(renderer,seed,nullptr) {}
Sunrise::Sunrise(SDL_Renderer* renderer,const VillageFilm& village) : Sunrise(renderer,0,&village) {}

void Sunrise::attach(SDL_Renderer* renderer) {
    texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,width,height));
    if (texture) SDL_SetTextureScaleMode(texture.get(),film ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
}

Sunrise::Sunrise(SDL_Renderer* renderer,unsigned seed,const VillageFilm* village) {
    Stage stage;
    const Sun sun(village);
    const auto sunX=sun.x,sunY=sun.y;
    auto view=panorama(stage,village,sun);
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
            if (village) c=mix(c,sun.tint(c),.55f);
            const float glint=unit((distance-.14f)*7)/(1+sq((x-sunX)/(19+distance*72)));
            river.push_back({x,y,glint});
        }
        // Accumulate light through openings in the treeline, fading the
        // shafts at the water's edge and on objects close to the camera.
        if (y>horizon-35 && !p.water && p.depth>12 && (village || x<width/2)) {
            float clear=0;
            for (int step=1;step<=20;++step) {
                const float f=step*.024f;
                const auto& q=view[int(y+(sunY-y)*f)*width+int(x+(sunX-x)*f)];
                clear+=unit((q.depth-23)/55);
            }
            c=c+sun.beam*(clear*sun.day.strength*.0105f*unit((y-horizon+35)/83.f)*unit((p.depth-12)/12)/
                          (1+sq((x-sunX)/137)+sq((y-horizon)/143.f)));
        }
        frame[i]=c*exposure(x,y);
        glow[i]=c*unit((c.r+c.g-328)/240);
    }
    std::vector<Light> tmp(view.size());
    soften(glow,9,tmp);
    soften(glow,9,tmp);
    for (size_t i=0;i<view.size();++i) frame[i]=frame[i]+glow[i]*.23f;
    if (village) {
        film=std::make_unique<Film>(*village,sun,view,frame,stage.cameraHeight);
    } else {
        animation=std::make_unique<Animation>(std::move(stage),view,frame,seed);
        soften(frame,1,tmp);
        soften(frame,1,tmp);
        animation->cacheWind(frame,view,glow,tmp);
    }
    pixels.resize(view.size());
    reflection.resize(view.size());
    for (size_t i=0;i<view.size();++i) {
        pixels[i]=frame[i].rgba();
        if (view[i].water) reflection[i]=pixels[i];
    }
    if (renderer) attach(renderer);
}

void Sunrise::render(SDL_Renderer* renderer,int w,int h,double time,GameSettings::Quality quality,int minuteOfDay) {
    if (!texture || w<=0 || h<=0) return;
    const double focusTime=film ? std::max(0.,time-DefeatShot::duration) : 0.;
    if (film) time=std::min(time,DefeatShot::duration);
    const bool still=quality==GameSettings::Economy;
    // The surface follows the flags while the underlying river keeps flowing.
    const int tick=still ? 0 : int(std::fmod(time,VillageWind::period)*24);
    const int frame=quality==GameSettings::Balanced ? tick-tick%2 : tick;
    bool animated=!film && animation->draw(pixels,time,quality,minuteOfDay);
    if (frame!=lastFrame) {
        using SunriseWater::shine;
        const int a=film ? frame*1024/96 : -int(std::round(VillageWind::travel(frame/24.)*256));
        const int b=frame*1024/72;
        renderBands(int(river.size()),[&](int index) {
            const auto& p=river[index];
            const int i=p.y*width+p.x;
            const auto ripple=[&](int y) { return SunriseWater::ripple(p.x,y,a,b); };
            const float wave=ripple(p.y);
            const int row=std::clamp(p.y+int(wave*(p.y-horizon)*.029f),horizon,height-1);
            const auto mirror=reflection[row*width+p.x];
            const auto c=mirror ? mirror : reflection[i];
            const float glitter=p.glint*(.5f*shine(wave)+.25f*(shine(ripple(p.y-1))+shine(ripple(p.y+1))));
            const Light water{float(c>>24),float((c>>16)&255),float((c>>8)&255)};
            const auto beam=film ? film->stage.sun.beam*film->stage.sun.day.strength : sunlight;
            const auto reflected=water+beam*(glitter*1.24f+.026f*wave);
            // Put live water behind the cast, even when the path skirts a lake.
            if (film) film->stage.base[i-film->stage.box.y*width]=reflected;
            else pixels[i]=reflected.rgba();
        });
    }
    if (film) animated=film->draw(pixels,time,quality);
    if ((animated || frame!=lastFrame) && SDL_UpdateTexture(texture.get(),nullptr,pixels.data(),width*sizeof(Uint32)))
        lastFrame=frame;
    if (film) {
        const auto src=film->camera(time);
        const float scale=std::min(w/480.f,h/270.f);
        const SDL_FRect dst{std::round((w-480*scale)*.5f),std::round((h-240*scale)*.5f),480*scale,240*scale};
        const float amount=DefeatShot::sample(DefeatShot::focus,
            focusTime*(std::size(DefeatShot::focus)-1)/DefeatShot::blurSeconds)*std::size(Film::radii);
        const int level=int(amount);
        auto* base=level ? film->blurred(renderer,pixels,level) : texture.get();
        if (!base) base=texture.get();
        SDL_SetTextureAlphaMod(base,255);
        SDL_RenderTexture(renderer,base,&src,&dst);
        const auto alpha=Uint8(std::lround((amount-level)*255));
        if (alpha) {
            if (auto* next=film->blurred(renderer,pixels,level+1)) {
                SDL_SetTextureAlphaMod(next,alpha);
                SDL_RenderTexture(renderer,next,&src,&dst);
            }
        }
        return;
    }
    // When the sunrise and the path cannot fit together, use the eased
    // 32-second MCP camera move. Economy holds the shot on the visitors.
    const float seconds=still ? 0.f : float(std::fmod(time,32.0));
    const float phase=unit(std::max(16-seconds,seconds-21)/7);
    const float village=phase*phase*(3-2*phase);
    const float scale=std::max(float(w)/width,float(h)/height)*1.045f;
    const float narrow=unit((530-w/scale)/200);
    const float k=scale*(1+.19f*narrow*village);
    const float drift=still ? 0.f : float(std::sin(time*.096));
    const float visible=w/k;
    const float riverCentre=std::min({width*.5f,menuSunX+visible*unit((visible-185)/900),menuSunX+visible*.5f-45});
    const float roadCentre=std::clamp(870.f-visible*.5f,riverCentre,772.f);
    const float centre=std::lerp(riverCentre,roadCentre,village);
    const float skyTop=std::min((height-h/k)*.8f,menuSunY-31.f);
    const float top=std::lerp(skyTop,std::max(skyTop,485-h/k),village);
    const SDL_FRect bounds{w*.5f-k*centre+drift*16*k,-top*k,width*k,height*k};
    SDL_RenderTexture(renderer,texture.get(),nullptr,&bounds);
}
