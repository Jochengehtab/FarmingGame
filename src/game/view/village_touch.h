#pragma once

#include <cmath>
#include "engine/ui/button_skin.h"
#include "engine/ui/display.h"
#include "game/i18n/language.h"
#include "game/model/game_settings.h"

// Use the existing button sheet. The same rectangles drive rendering and hit tests.
struct VillageTouch {
    enum Action { Group, Order, Clear, Jump, Cancel, None };
    struct Layout {
        float scale, bottom;
        int columns;
        float right;
        Layout(int w,int h) : scale(Display::controlScale(w,h,true)),columns(w>=1.25f*h ? 4 : 2) {
            // On a landscape tablet, fit one row beside the stick instead of
            // covering a second strip of the playable village.
            if (columns==4) scale=std::min(scale,(w-.5f*h)/314.f);
            bottom=h-6*scale;
            right=w-6*scale;
        }

        SDL_FRect button(Action action) const {
            const int index=action==Cancel ? 0 : 3-int(action);
            return {right-(74+78*(index%columns))*scale,bottom-(40+44*(index/columns))*scale,
                    74*scale,40*scale};
        }
        float top() const { return button(Group).y; }
        SDL_FRect notice(int w,int h,float width,float height) const {
            // Keep the entire prompt outside the thumb pad and the bottom row.
            const float stick=.44f*std::min(w,h);
            const bool narrow=w<1.25f*h;
            const float left=narrow ? 8.f : stick;
            width=std::min(width,w-left-8);
            const float edge=narrow ? std::min(top(),h-stick) : top();
            return {std::max(left,(w-width)*.5f),edge-height-4*scale,width,height};
        }
    };

    bool enabled=GameSettings::mobile;
    Action mode=None, pressed=None;
    std::optional<SDL_FingerID> finger, frame;

    void reset() {
        mode=pressed=None;
        finger.reset();
        frame.reset();
    }

    static Action at(SDL_FPoint point,Layout layout,bool cancel) {
        for (auto action : {Group,Order,Clear,Jump,Cancel}) {
            if ((action==Cancel)!=cancel) continue;
            const auto box=layout.button(action);
            if (SDL_PointInRectFloat(&point,&box)) return action;
        }
        return None;
    }

    void draw(SDL_Renderer* renderer,Layout layout,bool cancel,bool alive,bool selected) const {
        const auto button=[&](Action action,const char* name,bool available=true) {
            const auto box=layout.button(action);
            const auto state=!available ? ButtonSkin::Disabled : pressed==action ? ButtonSkin::Pressed :
                             mode==action ? ButtonSkin::Selected : ButtonSkin::Normal;
            ButtonSkin::draw(renderer,box,state,layout.scale);
            ButtonSkin::label(renderer,box,name,state,std::max(1,int(std::round(1.6f*layout.scale))));
        };
        if (cancel) return button(Cancel,i18n::tr("ABBRECHEN"));
        button(Group,i18n::tr("GRUPPE"));
        button(Order,i18n::tr("BEFEHL"),selected);
        button(Clear,i18n::tr("ABWAHL"));
        button(Jump,i18n::tr("SPRUNG"),alive);
    }
};
