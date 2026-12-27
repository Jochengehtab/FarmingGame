#include "button_skin.h"
#include "engine/ui/text.h"
#include "engine/view/figure_animations.h"

namespace ButtonSkin {
void Pointer::update(const SDL_Event& e, int w, int h) {
    switch (e.type) {
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        *this={};
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (!finger && e.motion.which!=SDL_TOUCH_MOUSEID) point={e.motion.x,e.motion.y};
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!finger && e.wheel.which!=SDL_TOUCH_MOUSEID) point={e.wheel.mouse_x,e.wheel.mouse_y};
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (finger || e.button.which==SDL_TOUCH_MOUSEID || e.button.button!=SDL_BUTTON_LEFT) break;
        point={e.button.x,e.button.y};
        if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) down=point;
        else down.reset();
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
        if (e.type==SDL_EVENT_FINGER_DOWN && !down) finger=e.tfinger.fingerID;
        if (finger!=e.tfinger.fingerID) break;
        point={e.tfinger.x*w,e.tfinger.y*h};
        if (e.type==SDL_EVENT_FINGER_DOWN) down=point;
        break;
    case SDL_EVENT_FINGER_CANCELED:
    case SDL_EVENT_FINGER_UP:
        if (finger==e.tfinger.fingerID) *this={};
        break;
    }
}

State Pointer::state(SDL_FRect box, bool selected, bool enabled) const {
    if (!enabled) return Disabled;
    if (SDL_PointInRectFloat(&point,&box)) {
        if (!down) return Hover;
        if (SDL_PointInRectFloat(&*down,&box)) return Pressed;
    }
    return selected ? Selected : Normal;
}

void draw(SDL_Renderer* renderer, SDL_FRect box, State state, float scale) {
    // SDL destroys the atlas with its renderer. Scenes and temporary panels
    // share one texture, including on a second renderer used for captures.
    constexpr auto key="morgenhain.buttons";
    const auto props=SDL_GetRendererProperties(renderer);
    auto* sheet=static_cast<SDL_Texture*>(SDL_GetPointerProperty(props,key,nullptr));
    if (!sheet) {
        sheet=FigureAnimations::load(renderer,"assets/buttons.png");
        if (!sheet) return;
        SDL_SetPointerProperty(props,key,sheet);
    }
    const SDL_FRect src{0,24.f*static_cast<int>(state),48,24};
    const SDL_FRect dst{std::round(box.x),std::round(box.y),std::round(box.w),std::round(box.h)};
    const float side=std::min(dst.w,dst.h);
    if (side<13) {
        if (side>0) SDL_RenderTexture(renderer,sheet,&src,&dst);
        return;
    }
    // Whole pixels keep the bevel continuous even at fractional zoom.
    const float pixel=std::clamp(std::round(scale>0?scale:side/28),1.f,std::floor((side-1)/12));
    SDL_RenderTexture9Grid(renderer,sheet,&src,6,6,6,6,pixel,&dst);
}

void label(SDL_Renderer* renderer, SDL_FRect box, const std::string& value, State state, int size) {
    const auto color=state==Disabled ? muted : state==Normal ? ivory : gold;
    Text text(size,color,1,renderer);
    text.fitLabel(value,box.w-8,box.h-6,size);
    const auto x=std::round(box.x+(box.w-text.measureTextWidth(value))/2);
    const auto y=std::round(box.y+(box.h-text.labelHeight(value))/2);
    text.drawText(x,y+(state==Pressed?1:0),value,false);
}
}
