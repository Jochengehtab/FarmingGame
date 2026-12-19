#include <SDL3/SDL_main.h>
#include "game/controller/application.h"
#include "game/controller/capture.h"
#include <cstring>

int main([[maybe_unused]] int argc, [[maybe_unused]] char* argv[]) {
    if (argc > 1 && std::strcmp(argv[1], "--capture-scene") == 0)
        return captureScene(argc, argv);
    Application app;
    if (!app.init()) {
        return 1;
    }
    app.run();
    return 0;
}