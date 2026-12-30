#pragma once

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include "engine/view/figure_animations.h"
#include "game/model/building_levels.h"
#include "game/model/entities/skeleton_encounter.h"

// Pixelart MCP fall clips. Each page holds five levels, two rows per level.
// Keep pages shared by simultaneous strikes, then release them after playback.
class BuildingCollapses {
    struct Page {
        int site, index;
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture;
        bool used;
    };
    std::vector<Page> pages;

public:
    using C=StrategyCampaign;
    using Cell=SpriteSequence::Cell;
    static constexpr int site(C::Kind kind,bool rival) {
        if (kind>=C::Hall && kind<=C::Depot) return int(kind)+(rival ? 5 : 0);
        if (kind==C::Infirmary && !rival) return 15;
        if (kind==C::Boathouse) return 16;
        return kind==C::Wall ? 10 : kind==C::BuilderHut ? 11 : -1;
    }
    static constexpr int post(int index) { return index>=0 && index<3 ? 12+index : -1; }

    void beginFrame() {
        std::erase_if(pages,[](const Page& p){return !p.used;});
        for (auto& p:pages) p.used=false;
    }

    Cell frame(SDL_Renderer* renderer,int building,int level,float left,SDL_FPoint foot,float zoom) {
        constexpr const char* names[]{"hall","barracks","mine","tower","depot",
            "rival_hall","rival_barracks","rival_mine","rival_tower","rival_depot",
            "wall","hut","post1","post2","post3","infirmary","boathouse"};
        if (left<=0 || !BuildingLevels::valid(level) || building<0 || building>=int(std::size(names))) return {};
        const int index=(level-1)/5;
        auto page=std::find_if(pages.begin(),pages.end(),[&](const Page& p) {
            return p.site==building && p.index==index;
        });
        if (page==pages.end()) {
            const auto file=std::string("assets/collapse_")+names[building]+".png";
            auto* sheet=FigureAnimations::loadLevel(renderer,file.c_str(),index+1);
            pages.push_back({building,index,{sheet,SDL_DestroyTexture},true});
            page=std::prev(pages.end());
        }
        page->used=true;
        if (!page->texture) return {};
        using B=SkeletonEncounter;
        const int pose=std::clamp(int((1-left/B::collapseDuration)*B::collapseFrames+.0001f),0,B::collapseFrames-1);
        Cell cell;
        FigureAnimations::drawCell(renderer,page->texture.get(),pose,8,128,120,{64,96},foot,zoom,
            SDL_FLIP_NONE,{255,255,255,255},240*((level-1)%5),&cell);
        return cell;
    }

    static void draw(SDL_Renderer* renderer,const Cell& cell) {
        SpriteSequence::ReflectionPass::reflect(renderer,cell.texture,cell.source,cell.target,cell.flip);
        SDL_RenderTexture(renderer,cell.texture,&cell.source,&cell.target);
    }
};
