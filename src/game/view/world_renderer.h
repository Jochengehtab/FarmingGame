#pragma once
#include "engine/ui/display.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "game/view/render_bands.h"
#include "game/view/water_surface.h"
#include "game/view/world_light.h"
#include "game/view/visible_texture.h"

#include "game/model/world_model.h"
#include "engine/utils/helper.h"

class WorldRenderer {
public:
    WorldLight light;
    explicit WorldRenderer(WorldModel& model)
        : light(nullptr,model), renderer(nullptr),worldModel(model),texture(nullptr),waterTexture(nullptr) {
        cacheWaterCells();
    }
    WorldRenderer(SDL_Renderer* r,WorldModel& model) : WorldRenderer(model) { attach(r); }

    void prepareOpening(Daylight sky) {
        light.prepare(sky);
        const auto& base=worldModel.getPixels();
        opaque=std::all_of(base.begin(),base.end(),[](Uint32 pixel){ return (pixel&255)==255; });
        refreshWater(0,{0,0,MAP_WIDTH,MAP_HEIGHT});
    }

    // Both layers are ready in CPU memory. Keep each transfer below 2 MiB.
    bool uploadOpening() {
        const int end=MAP_HEIGHT+MAP_HEIGHT/waterStep;
        if (uploadRow>=end) return true;
        const bool water=uploadRow>=MAP_HEIGHT;
        const int row=water ? uploadRow-MAP_HEIGHT : uploadRow;
        const int stride=water ? MAP_WIDTH/waterStep : MAP_WIDTH;
        const int remaining=(water ? end : MAP_HEIGHT)-uploadRow;
        const SDL_Rect area{0,row,stride,std::min(2*1024*1024/(4*stride),remaining)};
        const auto* pixels=water ? waterBuffer.data() : worldModel.getPixels().data();
        auto* layer=water ? waterTexture : texture;
        if (!layer || !SDL_UpdateTexture(layer,&area,pixels+row*stride,stride*sizeof(Uint32))) {
            // Let the regular render path retry a failed upload.
            waterFrame=-1;
            uploadRow=end;
            return true;
        }
        uploadRow+=area.h;
        if (uploadRow==MAP_HEIGHT) worldModel.clearDirty();
        return uploadRow==end;
    }

    void attach(SDL_Renderer* r) {
        renderer=r;
        light.attach(r);
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                    SDL_TEXTUREACCESS_STATIC, MAP_WIDTH, MAP_HEIGHT);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

        // Regional maps paint one colour per cell. Projected villages also
        // contain fine streams and snow and need every source pixel.
        // GLES accepts RGBA bytes directly. Store packed RRGGBBAA words
        // in byte order at the final write, avoiding SDL's per-upload copy.
        waterTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                         MAP_WIDTH / waterStep, MAP_HEIGHT / waterStep);
        if (waterTexture) {
            SDL_SetTextureScaleMode(waterTexture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(waterTexture, SDL_BLENDMODE_BLEND);
        }
    }


    ~WorldRenderer() {
        if (shore) SDL_DestroyTexture(shore);
        if (ocean) SDL_DestroyTexture(ocean);
        if (waterTexture) SDL_DestroyTexture(waterTexture);
        if (texture) SDL_DestroyTexture(texture);
    }

    void update(double dt) {
        waterTime += std::max(0.0, dt);
    }

    void render(const float zoom, const float offX, const float offY) {
        int width, height;
        if (zoom <= 0 || !Display::size(renderer, &width, &height)) return;
        const SDL_FRect screen{0, 0, static_cast<float>(width), static_cast<float>(height)};
        const SDL_FRect dst{offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom};
        // The scene sets the sky just before drawing. Balanced quality samples
        // the water less often, but the wind still turns with the village flags.
        const double frame=std::floor(waterTime*10);
        if (waterTexture) {
            const auto view=waterWindow(dst,screen,0);
            if (frame!=waterFrame || std::abs(light.sky.west-waterSky.west)>.01f ||
                std::abs(light.sky.warmth-waterSky.warmth)>.01f || std::abs(light.sky.night-waterSky.night)>.01f ||
                view.x<waterArea.x || view.y<waterArea.y ||
                view.x+view.w>waterArea.x+waterArea.w || view.y+view.h>waterArea.y+waterArea.h)
                refreshWater(frame,waterWindow(dst,screen,64));
        }
        // Sync texture if model changed
        if (worldModel.isDirty()) {
            SDL_UpdateTexture(texture, nullptr, worldModel.getPixels().data(), MAP_WIDTH * sizeof(uint32_t));
            const auto& base=worldModel.getPixels();
            opaque=std::all_of(base.begin(),base.end(),[](Uint32 pixel){ return (pixel&255)==255; });
            worldModel.clearDirty();
        }
        if (waterTexture && (offX > 0 || offY > 0 || offX + dst.w < width || offY + dst.h < height))
            renderOcean(zoom, dst, screen);

        if (SDL_HasRectIntersectionFloat(&screen, &dst)) {
            drawVisible(renderer, texture, dst, screen, waterStep);
            if (waterTexture && waterArea.w) drawVisible(renderer, waterTexture, dst, screen);
        }
        light.render(dst,screen);
        renderSelection(zoom, offX, offY);
    }


private:
    double waterTime = 0.0;
    int uploadRow=0;
    SDL_Renderer* renderer;
    WorldModel& worldModel;
    SDL_Texture* texture;

    static constexpr int waterWidth = MAP_WIDTH / PIXEL_SIZE;
    static constexpr int waterHeight = MAP_HEIGHT / PIXEL_SIZE;
    SDL_Texture* waterTexture;
    const int waterStep=worldModel.singleMap ? 1 : PIXEL_SIZE;
    SDL_Rect waterArea{}; // Valid region in original map pixels, aligned to whole cells.
    std::vector<Uint32> waterBuffer;

    static SDL_Rect waterWindow(SDL_FRect map,SDL_FRect screen,int padding) {
        const float dx=map.w/waterWidth,dy=map.h/waterHeight;
        const auto edge=[](float v,int extent) { return int(std::clamp(v,0.f,float(extent))); };
        const int x=edge(std::floor(-map.x/dx)*PIXEL_SIZE-padding,MAP_WIDTH);
        const int y=edge(std::floor(-map.y/dy)*PIXEL_SIZE-padding,MAP_HEIGHT);
        const int right=edge(std::ceil((screen.w-map.x)/dx)*PIXEL_SIZE+padding,MAP_WIDTH);
        const int bottom=edge(std::ceil((screen.h-map.y)/dy)*PIXEL_SIZE+padding,MAP_HEIGHT);
        return {x,y,right-x,bottom-y};
    }

    bool inWaterArea(int x,int y) const {
        return x>=waterArea.x && x<waterArea.x+waterArea.w && y>=waterArea.y && y<waterArea.y+waterArea.h;
    }
    static constexpr int oceanSize = 2 * WaterSurface::size;
    static constexpr int shelf = 28;
    SDL_Texture* ocean = nullptr;
    SDL_Texture* shore = nullptr;
    double waterFrame = -1, oceanFrame = -1, windTravel = 0;

    struct WaterCell {
        WorldModel::WaterKind kind;
        bool foam;
        int lakeId = -1;
        Uint32 mirror = 0;
    };
    std::vector<WaterCell> waterCells;
    struct Inlet {
        enum Type : Uint8 { Sea, DeepLake, ShallowLake };
        Uint16 x;
        Uint8 line;
        Type type;
        Uint32 mirror;
    };
    std::vector<Inlet> inlets;
    std::array<std::size_t,waterHeight+1> inletRows{};
    Daylight waterSky;
    std::array<float,oceanSize> glare{};
    std::array<SDL_Color,4> skyColors{};
    struct WaterArt {
        std::array<std::array<SDL_Color,4>,6> ramp{};
        std::array<std::array<Uint8,24*7>,8> glints{};
    };
    static const WaterArt& waterArt();
    void reflectSky();
    Uint32 reflectBank(int x,int y,int step) const;
    Uint32 surfaceColor(int column,int x,int y,int phase,bool deep,Uint32 mirror,float specular) const;
    void drawInlets(char* row,int pitch,int phase,int gy) const;

    struct LakeMotion {
        double speed;
        int patternX, patternY;
        int phase = 0;
    };
    std::vector<LakeMotion> lakes;

    void cacheWaterCells() {
        using Kind = WorldModel::WaterKind;
        waterCells.resize(waterWidth * waterHeight);
        for (int gy = 0; gy < waterHeight; ++gy) {
            inletRows[gy]=inlets.size();
            for (int gx = 0; gx < waterWidth; ++gx) {
                const int x = gx * PIXEL_SIZE, y = gy * PIXEL_SIZE;
                auto& cell = waterCells[gy * waterWidth + gx];
                // Only complete offshore blocks can take a 4x4 stamp. The
                // projected streams below are drawn at native map resolution.
                if (worldModel.singleMap) {
                    bool offshore=true;
                    for (int j=0;j<PIXEL_SIZE && offshore;++j) for (int i=0;i<PIXEL_SIZE;++i)
                        if (worldModel.getWaterKindAt(float(x+i),float(y+j))!=Kind::Sea) { offshore=false; break; }
                    if (!offshore) {
                        // A single projected lake or rock face can be narrower than a map cell.
                        // Keep each band ordered by x for clipped water uploads.
                        for (int i=x;i<x+PIXEL_SIZE;++i) for (int j=y;j<y+PIXEL_SIZE;++j) {
                            const auto kind=worldModel.getWaterKindAt(float(i),float(j));
                            if (kind!=Kind::Lake && kind!=Kind::Sea) continue;
                            const auto type=kind==Kind::Sea ? Inlet::Sea :
                                (worldModel.getPixels()[idx(i,j)]>>24)<32 ? Inlet::DeepLake : Inlet::ShallowLake;
                            inlets.push_back({Uint16(i),Uint8(j-y),type,reflectBank(i,j,1)});
                        }
                        continue;
                    }
                }
                cell.kind = worldModel.getWaterKindAt(static_cast<float>(x), static_cast<float>(y));
                if (cell.kind == Kind::None || cell.kind == Kind::River) continue;
                cell.mirror=reflectBank(x,y,PIXEL_SIZE);
                if (cell.kind == Kind::Lake) {
                    cell.lakeId = worldModel.getLakeIdAt(x, y);
                    if (cell.lakeId == static_cast<int>(lakes.size())) {
                        const auto hash = WaterSprites::hashCell(cell.lakeId, 71);
                        lakes.push_back({1.8 + ((hash >> 16) & 255u) * (2.0 / 255),
                                         static_cast<int>(hash & 255u), static_cast<int>((hash >> 8) & 255u)});
                    }
                }
                const auto wet = [&](int px, int py) {
                    return !inBounds(px, py) || worldModel.getWaterKindAt(static_cast<float>(px), static_cast<float>(py)) != Kind::None;
                };
                const int wetNeighbors = wet(x - PIXEL_SIZE, y) + wet(x + PIXEL_SIZE, y)
                                       + wet(x, y - PIXEL_SIZE) + wet(x, y + PIXEL_SIZE);
                cell.foam = wetNeighbors < 4;
            }
        }
        inletRows[waterHeight]=inlets.size();
    }

    void drawSeaCrests(void* pixels, int pitch, double frame, bool offshore = false) const {
        const int width = offshore ? oceanSize : waterWidth, height = offshore ? oceanSize : waterHeight;
        const int block = offshore ? 1 : PIXEL_SIZE/waterStep;
        constexpr int spacing = 20;
        for (int gy = 0; gy < height; gy += spacing) {
            for (int gx = 0; gx < width; gx += spacing) {
                const auto hash = WaterSprites::hashCell(gx + 41, gy + 19);
                const int period = 44 + static_cast<int>((hash >> 16) & 31u);
                const double phase = std::fmod(frame + (hash & 255u), period) / period;
                if (phase >= 0.72) continue;
                const double life = phase / 0.72;
                const int strength = static_cast<int>(75.0 * std::sin(life * 3.141592653589793));
                const double speed=1.1+((hash>>24)&7u)*.17;
                const int left=gx+int((hash>>8)&15u)+int(std::round(windTravel*speed));
                const int top=gy+int((hash>>12)&15u);
                const bool flash=(hash&3u)!=0;
                const auto paint=[&](int x, int y, int tone) {
                    x += left;
                    y += top;
                    if (offshore) {
                        x = (x + oceanSize) % oceanSize;
                        y = (y + oceanSize) % oceanSize;
                    } else {
                        if (!inWaterArea(x*PIXEL_SIZE,y*PIXEL_SIZE)) return;
                        const auto& cell = waterCells[y * waterWidth + x];
                        if (cell.kind != WorldModel::WaterKind::Sea || cell.foam) return;
                    }
                    const auto color=flash ? skyColors[tone] : waterArt().ramp[5][tone+1];
                    const int opacity=flash ? int(strength*(.25f+glare[x])) : strength/2;
                    if (!offshore) {
                        x-=waterArea.x/PIXEL_SIZE;
                        y-=waterArea.y/PIXEL_SIZE;
                    }
                    for (int line = 0; line < block; ++line) {
                        auto* row = reinterpret_cast<std::uint32_t*>(static_cast<char*>(pixels) + (y * block + line) * pitch);
                        const auto base = SDL_Swap32BE(row[x * block]);
                        const auto blend = [&](int shift, int channel) {
                            const int original = static_cast<int>((base >> shift) & 255u);
                            return static_cast<std::uint32_t>(original + (channel - original) * opacity / 100);
                        };
                        const auto rgba=(blend(24, color.r) << 24) | (blend(16, color.g) << 16) |
                                        (blend(8, color.b) << 8) | (base & 255u);
                        std::fill_n(row + x * block, block, SDL_Swap32BE(rgba));
                    }
                };
                const bool flip=(hash&256u)!=0;
                if (flash) {
                    const auto& cel=waterArt().glints[size_t(life*8)];
                    for (int i=0;i<24*7;++i) if (cel[i]) paint(flip ? 23-i%24 : i%24,i/24,cel[i]-1);
                } else {
                    const auto& crest=WaterSurface::windCrest[size_t(life*WaterSurface::windCrest.size())];
                    WaterSprites::forEachPixel(crest,flip,paint);
                }
            }
        }
    }

    // Continue the map's elevation briefly into a narrow tidal shelf. Force
    // river mouths to stay open, and leave the selectable map untouched.
    void prepareShore() {
        constexpr int w = waterWidth + 2 * shelf, h = waterHeight + 2 * shelf;
        std::vector<std::uint32_t> pixels(w * h);
        for (int y = -shelf; y < waterHeight + shelf; ++y) {
            for (int x = -shelf; x < waterWidth + shelf; ++x) {
                const int gx = std::clamp(x, 0, waterWidth - 1), gy = std::clamp(y, 0, waterHeight - 1);
                auto& pixel = pixels[(y + shelf) * w + x + shelf];
                const auto edge = waterCells[gy * waterWidth + gx].kind;
                if (gx == x && gy == y) {
                    // Overlap the coast to hide rounding seams at fractional zoom.
                    if (edge == WorldModel::WaterKind::None)
                        pixel = worldModel.getPixels()[idx(gx * PIXEL_SIZE, gy * PIXEL_SIZE)];
                    continue;
                }
                const double d = std::hypot(x - gx, y - gy);
                double height = worldModel.terrainHeight(x, y) - d * (0.008 + d * 0.0006);
                if (edge == WorldModel::WaterKind::River) height = seaLevel - 0.004 * d;
                if (height >= seaLevel) {
                    pixel = WaterSurface::rgba(height < seaLevel + 0.03 ? SAND : height < 0.60 ? GRASS : FOREST);
                } else if (height > seaLevel - 0.04) {
                    const auto water = WaterSurface::sampleSeaBase(false, x + WaterSurface::size, y + WaterSurface::size);
                    const auto alpha = static_cast<std::uint32_t>(210 * std::min(1.0, (height - seaLevel + 0.04) / 0.02));
                    pixel = (water & 0xffffff00u) | alpha;
                }
            }
        }
        for (int i = w + 1; i < w * (h - 1) - 1; ++i) {
            const auto dry = [&](int p) { return (pixels[p] & 255u) == 255u; };
            if (dry(i) || !(dry(i - 1) || dry(i + 1) || dry(i - w) || dry(i + w))) continue;
            const auto foam = WaterSurface::bankFoam(i % w + 2 * (i / w) - 3 * shelf, 2);
            if (foam.a >= 170) pixels[i] = WaterSurface::rgba(foam);
        }
        shore = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (!shore) return;
        SDL_UpdateTexture(shore, nullptr, pixels.data(), w * sizeof(std::uint32_t));
        SDL_SetTextureBlendMode(shore, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(shore, SDL_SCALEMODE_NEAREST);
    }

    bool opaque=false;
    std::array<int,4> oceanMargins{};

    void refreshOcean(const std::array<int,4>& margins) {
        void* pixels = nullptr;
        int pitch = 0;
        if (!SDL_LockTexture(ocean, nullptr, &pixels, &pitch)) return;
        const int phase=int(std::round(windTravel*24));
        // The ocean repeats from the map origin. A texel is needed if
        // any copy can appear in one of the four exposed strips.
        const auto exposed=[](int extent,int before,int after) {
            std::array<bool,oceanSize> mask{};
            for (int i=0;i<before;++i) mask[oceanSize-1-i]=true;
            for (int i=0;i<after;++i) mask[(extent+i)%oceanSize]=true;
            return mask;
        };
        const auto columns=exposed(waterWidth,margins[0],margins[1]);
        const auto rows=exposed(waterHeight,margins[2],margins[3]);
        renderBands(oceanSize,[&](int y) {
            auto* row=reinterpret_cast<Uint32*>(static_cast<char*>(pixels)+y*pitch);
            for (int x=0;x<oceanSize;++x)
                row[x]=rows[y] || columns[x] ? SDL_Swap32BE(surfaceColor(x,2*x,2*y,phase,true,0,1)) : 0;
        });
        drawSeaCrests(pixels, pitch, waterFrame, true);
        SDL_UnlockTexture(ocean);
        oceanFrame = waterFrame;
        oceanMargins=margins;
    }

    void renderOcean(float zoom, const SDL_FRect& map, const SDL_FRect& screen) {
        if (!ocean) {
            ocean = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, oceanSize, oceanSize);
            if (!ocean) return;
            SDL_SetTextureScaleMode(ocean, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(ocean, SDL_BLENDMODE_NONE);
            if (!worldModel.singleMap) prepareShore();
        }
        // Pad for rounded tile edges and small camera movements within one tick.
        const auto margin=[&](float gap) {
            if (!opaque || zoom<.1f) return oceanSize;
            const float size=std::max(0.f,gap)/(PIXEL_SIZE*zoom);
            return int(std::min(float(oceanSize),8+16*std::ceil(size/16)));
        };
        std::array margins{margin(map.x),margin(screen.w-map.x-map.w),
                           margin(map.y),margin(screen.h-map.y-map.h)};
        if (oceanFrame==waterFrame) {
            for (size_t i=0;i<margins.size();++i)
                margins[i]=std::max(margins[i],oceanMargins[i]);
        }
        if (oceanFrame!=waterFrame || margins!=oceanMargins) refreshOcean(margins);

        // Adjacent copies share rounded boundaries at fractional zoom.
        const float span = oceanSize * PIXEL_SIZE * zoom;
        const float startX = map.x - std::ceil(map.x / span) * span;
        const float startY = map.y - std::ceil(map.y / span) * span;
        for (float y = startY; y < screen.h; y += span) for (float x = startX; x < screen.w; x += span) {
            const SDL_FRect tile{std::round(x), std::round(y),
                                 std::round(x + span) - std::round(x), std::round(y + span) - std::round(y)};
            drawVisible(renderer, ocean, tile, screen);
        }
        if (shore) {
            const float edge = shelf * PIXEL_SIZE * zoom;
            const SDL_FRect dst{map.x - edge, map.y - edge, map.w + 2 * edge, map.h + 2 * edge};
            drawVisible(renderer, shore, dst, screen);
        }
    }

    void drawMountainSnow(void* pixels,int pitch,double frame) const;
    void drawStreams(void* pixels,int pitch,double frame) const;

    void refreshWater(double frame,SDL_Rect area) {
        if (frame!=waterFrame)
            windTravel=VillageWind::travel(light.sky.windSeconds>=0 ? light.sky.windSeconds : frame/10.);
        waterFrame = frame;
        oceanFrame = -1;
        reflectSky();
        using Kind = WorldModel::WaterKind;
        constexpr int tidePeriod = WaterSurface::size * 6;
        // Keep the lake texture fixed and animate the light on its surface.
        for (auto& lake : lakes)
            lake.phase = int(std::round(windTravel * lake.speed * 5));
        const int seaPhase=int(std::round(windTravel*24));
        constexpr auto deepWater = WaterSurface::rgba(DEEP_WATER);
        // Use the full coordinate range to preserve the exact authored foam pattern.
        static const auto foamColors = [] {
            std::array<std::uint32_t, tidePeriod + waterWidth + 2 * waterHeight> colors{};
            for (int i = 0; i < static_cast<int>(colors.size()); ++i) {
                const auto foam = WaterSurface::bankFoam(i - tidePeriod, 2);
                if (foam.a >= 170) colors[i] = WaterSurface::rgba(foam);
            }
            return colors;
        }();
        const SDL_Rect upload{area.x/waterStep,area.y/waterStep,area.w/waterStep,area.h/waterStep};
        waterArea=area;
        if (!area.w || !area.h) return;
        // SDL's GLES2 backend uploads the entire streaming texture on
        // unlock. Pack the visible rows for one explicit subimage upload.
        const auto count=std::size_t(upload.w)*upload.h;
        if (waterBuffer.size()<count) waterBuffer.resize(count);
        void* pixels=waterBuffer.data();
        const int pitch=upload.w*sizeof(Uint32);
        const int block=PIXEL_SIZE/waterStep;
        renderBands(area.h/PIXEL_SIZE,[&](int lineIndex) {
            const int gy = area.y/PIXEL_SIZE+lineIndex;
            auto* row = static_cast<char*>(pixels) + lineIndex*block*pitch;
            auto* blocks = reinterpret_cast<std::uint32_t*>(row);
            for (int gx=area.x/PIXEL_SIZE;gx<(area.x+area.w)/PIXEL_SIZE;++gx) {
                const int x = (gx-area.x/PIXEL_SIZE)*block;
                const auto& cell = waterCells[gy * waterWidth + gx];
                const auto kind = cell.kind;
                if (kind == Kind::None || kind == Kind::River) {
                    std::fill_n(blocks + x, block, 0);
                    continue;
                }

                const bool deep = worldModel.getPixels()[idx(gx*PIXEL_SIZE, gy*PIXEL_SIZE)] == deepWater;
                int sx = gx, sy = gy;
                int foamTide = 0;
                int phase=seaPhase;
                if (kind == Kind::Lake) {
                    const auto& lake = lakes[cell.lakeId];
                    sx = gx + lake.patternX;
                    sy = gy + lake.patternY;
                    foamTide = lake.patternX;
                    phase=2*lake.phase;
                }
                auto pixel=surfaceColor(gx,2*sx,2*sy,phase,deep,cell.mirror,kind==Kind::Lake ? .42f : 1.f);

                if (cell.foam) {
                    const auto foam = foamColors[gx + 2 * gy - foamTide + tidePeriod];
                    if (foam) {
                        int alpha = std::clamp(int(foam & 255u) + int((pixel>>16)&255u)/3-24, 0, 255);
                        // Keep the larger offshore foam pixels subtle beside the fine rock faces.
                        if (worldModel.singleMap) alpha=alpha*2/5;
                        pixel = (foam & 0xffffff00u) | static_cast<std::uint32_t>(alpha);
                    }
                }
                std::fill_n(blocks + x, block, SDL_Swap32BE(pixel));
            }
            for (int line = 1; line < block; ++line)
                std::memcpy(row + line * pitch, row, upload.w * sizeof(std::uint32_t));
            // Partial cells are disjoint from the complete sea cells used by crests.
            if (inletRows[gy]!=inletRows[gy+1]) drawInlets(row,pitch,seaPhase,gy);
        });
        drawSeaCrests(pixels, pitch, frame);
        if (worldModel.singleMap) drawMountainSnow(pixels,pitch,frame);
        drawStreams(pixels,pitch,frame);
        if (renderer && !SDL_UpdateTexture(waterTexture,&upload,pixels,pitch)) waterArea={};
    }

    void renderSelection(const float zoom, const float offX, const float offY) const {
        const Selection& selection = worldModel.getSelection();

        if (!selection.active) return;

        const float size = std::max(14.0f, 3.0f * PIXEL_SIZE * zoom);
        const float centerX = offX + (selection.x + PIXEL_SIZE * 0.5f) * zoom;
        const float centerY = offY + (selection.y + PIXEL_SIZE * 0.5f) * zoom;
        const float left = std::round(centerX - size * 0.5f);
        const float top = std::round(centerY - size * 0.5f);
        const float thickness = std::clamp(std::round(zoom), 1.0f, 3.0f);

        const SDL_FRect frame{left, top, size, size};
        const SDL_FRect shadow{left - 1, top - 1, size + 2, size + 2};
        SDL_SetRenderDrawColor(renderer, 33, 46, 55, 255);
        SDL_RenderRect(renderer, &shadow);

        const float head = static_cast<float>(std::fmod(waterTime / 2.4, 1.0)) * 4.0f;
        const SDL_FPoint corners[] = {{frame.x, frame.y}, {frame.x + frame.w, frame.y},
                                      {frame.x + frame.w, frame.y + frame.h}, {frame.x, frame.y + frame.h}};
        const SDL_FPoint directions[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
        constexpr int segments = 12;
        for (int side = 0; side < 4; ++side) {
            const auto start = corners[side];
            const auto dir = directions[side];
            for (int segment = 0; segment < segments; ++segment) {
                const float from = static_cast<float>(segment) / segments;
                const float to = static_cast<float>(segment + 1) / segments;
                const float distance = std::abs(side + (from + to) * 0.5f - head);
                const float glint = std::max(0.0f, 1.0f - std::min(distance, 4.0f - distance) / 0.48f);
                SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(208 + 47 * glint),
                                      static_cast<Uint8>(226 + 29 * glint), static_cast<Uint8>(234 + 21 * glint), 255);
                const SDL_FRect stroke{
                    start.x + dir.x * size * (dir.x < 0 ? to : from) - (side == 1 ? thickness : 0),
                    start.y + dir.y * size * (dir.y < 0 ? to : from) - (side == 2 ? thickness : 0),
                    dir.x != 0 ? size / segments : thickness,
                    dir.y != 0 ? size / segments : thickness
                };
                SDL_RenderFillRect(renderer, &stroke);
            }
        }
    }
};
