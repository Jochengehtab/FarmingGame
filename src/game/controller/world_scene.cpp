#include "world_scene.h"
#include "scene_factory.h"
#include "tutorial.h"
#include <charconv>

std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes) {
    return std::make_unique<WorldScene>(renderer, scenes);
}

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm)
    : renderer(r),
      sceneManager(sm),
      worldView(renderer, worldModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer)
{
    int w,h;
    SDL_GetRenderOutputSize(r,&w,&h);
    camera.zoom=std::min(float(w)/MAP_WIDTH,float(h)/MAP_HEIGHT);
    camera.offsetX=(w-MAP_WIDTH*camera.zoom)/2;
    camera.offsetY=(h-MAP_HEIGHT*camera.zoom)/2;
    // Only active saves are destinations. Archives and interrupted writes stay off the map.
    if (!sm.villageDirectory.empty()) {
        auto latest=std::filesystem::file_time_type::min();
        std::error_code ec;
        for (std::filesystem::directory_iterator it(sm.villageDirectory,ec),end; !ec && it!=end; it.increment(ec)) {
            const auto file=it->path().filename().string();
            if (!file.starts_with("village-") || !file.ends_with(".sav") || file.size()<=12) continue;
            std::uint64_t id;
            const auto stop=file.data()+file.size()-4;
            const auto result=std::from_chars(file.data()+8,stop,id);
            if (result.ec!=std::errc{} || result.ptr!=stop) continue;
            Point site{int(id>>16&65535),int(id&65535)};
            if (!inBounds(site.x,site.y)) continue;
            regions.push_back(site);
            std::error_code error;
            const auto saved=it->last_write_time(error);
            if (!error && saved>latest) { last=site; latest=saved; }
        }
    }
    ui.addButton("ZUM DORF", [this] { openRegion(last); });
    ui.addButton("TUTORIAL", [this] {
        tutorial=std::make_unique<Tutorial>(renderer,worldModel,camera);
    });
}

WorldScene::~WorldScene() = default;

void WorldScene::openRegion(Point point) {
    float nearest=14.f;
    for (const auto& site:regions) {
        const float gap=std::hypot(float(point.x-site.x),float(point.y-site.y))*camera.zoom;
        if (gap<nearest) { nearest=gap; last=site; }
    }
    if (nearest==14.f) {
        if (!inBounds(point.x,point.y)) return;
        last={point.x/PIXEL_SIZE*PIXEL_SIZE,point.y/PIXEL_SIZE*PIXEL_SIZE};
        regions.push_back(last);
    }
    worldModel.selectTile(last.x,last.y);
    sceneManager.enterScene(makeTileScene(renderer,sceneManager,worldModel.getSelection()));
}

void WorldScene::handleEvent(SDL_Event& event) {
    if (tutorial) {
        if (tutorial->handleEvent(event)) tutorial.reset();
        return;
    }
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    // Let the finger events handle taps and panning.
    if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        && event.button.which == SDL_TOUCH_MOUSEID) return;
    if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID) return;

    switch (event.type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event);
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            if (const auto tap = mouse.handleTouch(event, static_cast<float>(winW), static_cast<float>(winH))) {
                const auto worldPos = camera.screenToWorld(tap->screenX, tap->screenY);
                openRegion(worldPos);
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            mouse.handleMouseDown(event);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            mouse.calculateMotionOffset(event);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            auto click = mouse.handleMouseRelease(event);
            if (click.has_value()) {
                const Point worldPos = camera.screenToWorld(click->screenX, click->screenY);
                openRegion(worldPos);
            }
            break;
        }
        default:
            break;
    }
}

void WorldScene::update(double dt) {
    if (tutorial) {
        tutorial->update(dt,worldView);
        return;
    }
    keyboard.update();
    worldView.update(dt);
}

SDL_FPoint WorldScene::captureFrame(double progress, double dt) {
    capturing = true;
    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    // Keep the map's logical pixels the same size throughout the pan.
    const float fit = std::max(static_cast<float>(width) / MAP_WIDTH,
                               static_cast<float>(height) / MAP_HEIGHT);
    camera.zoom = std::ceil(1.15f * fit * PIXEL_SIZE) / PIXEL_SIZE;
    const float eased = static_cast<float>(progress * progress * (3.0 - 2.0 * progress));
    camera.offsetX = -(MAP_WIDTH * camera.zoom - width) * (0.15f + 0.7f * eased);
    camera.offsetY = -(MAP_HEIGHT * camera.zoom - height) * (0.35f + 0.3f * eased);
    update(dt);
    return camera.snapCaptureOffset();
}

void WorldScene::render(double fps) {
    if (tutorial) {
        tutorial->render(worldView);
        return;
    }
    worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
    if (capturing) return;
    for (const auto& site:regions) {
        const SDL_FPoint p{site.x*camera.zoom+camera.offsetX,site.y*camera.zoom+camera.offsetY};
        FigureAnimations::drawCell(renderer,pins.get(),0,7,12,12,{6,6},p,2,SDL_FLIP_NONE);
    }
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    Text label(w>=550?2:1,{255,226,154,255},1,renderer);
    label.drawText(20,20,"WELTKARTE   /   "+std::to_string(regions.size())+" GEBIETE",true,{22,28,47,238},10);
    label.setColor({238,246,221,255});
    label.drawText(20,50,regions.empty() ? "FELD WAEHLEN UND LAGE ANSEHEN" :
        "HAUS BESUCHEN ODER NEUES FELD WAEHLEN",true,{22,28,47,218},10);
    ui.render(fps,std::max(550,w-115));
}
