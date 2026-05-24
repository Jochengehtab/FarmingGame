#include <SDL3/SDL_main.h>
#include "game/controller/application.h"

int main([[maybe_unused]] int argc, [[maybe_unused]] char* argv[]) {
    Application app;
    if (!app.init()) {
        return 1;
    }
    app.run();
    return 0;
}