// NEBULA HUB — Main Entry Point
// PS4 Homebrew | OpenOrbis Toolchain | SDL2

#include "nebula.h"
#include "ui/renderer.h"
#include "ui/screens.h"
#include "net/fetcher.h"
#include "db/database.h"
#include "input/controller.h"
#include "install/installer.h"

#include <sys/types.h>   // defines u_short/u_int needed by orbis/_types/kernel.h

#include <orbis/libkernel.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include <orbis/Pad.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

#include <cstdio>
#include <cstring>

// ─────────────────────────────────────────────
//  Boot
// ─────────────────────────────────────────────

int main() {

    // PS4 service init
    const int userInit = sceUserServiceInitialize(nullptr);
    if (userInit < 0) {
        std::printf("[NEBULA HUB] sceUserServiceInitialize failed: 0x%08X\n",
                    static_cast<unsigned int>(userInit));
        return 1;
    }

    const int padInit = scePadInit();
    if (padInit < 0) {
        std::printf("[NEBULA HUB] scePadInit failed: 0x%08X\n",
                    static_cast<unsigned int>(padInit));
        return 1;
    }

    OrbisUserServiceUserId userId = 0;
    const int userResult = sceUserServiceGetInitialUser(&userId);
    if (userResult < 0) {
        std::printf("[NEBULA HUB] sceUserServiceGetInitialUser failed: 0x%08X\n",
                    static_cast<unsigned int>(userResult));
        return 1;
    }

    // SDL init
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("[NEBULA HUB] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    // TTF_Init() is not used; the renderer draws text with its built-in bitmap font.

    SDL_Window* window = SDL_CreateWindow(
        "NEBULA HUB",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        SCREEN_W, SCREEN_H,
        SDL_WINDOW_FULLSCREEN
    );

    if (!window) {
        std::printf("[NEBULA HUB] SDL_CreateWindow failed: %s\n", SDL_GetError());
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        std::printf("[NEBULA HUB] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    if (SDL_RenderSetLogicalSize(renderer, SCREEN_W, SCREEN_H) != 0) {
        std::printf("[NEBULA HUB] SDL_RenderSetLogicalSize failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    // Core systems
    Renderer  gfx(renderer);
    Database  db;
    Fetcher   net;
    Controller ctrl(userId);
    Installer installer(userId);

    db.load("/data/NEBULAHUB/db.json");
    net.setManifestUrl(MANIFEST_URL);

    // Fetch manifest in background if stale
    if (db.isStale()) {
        net.fetchManifestAsync([&](bool ok) {
            if (ok) db.importManifest(net.getManifest());
        });
    }

    // UI state machine
    ScreenManager screens(gfx, db, net, ctrl, installer);
    screens.push(ScreenID::Home);

    // Main loop
    bool running = true;
    while (running) {

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
        }

        net.pumpCallbacks();
        ctrl.poll();

        if (ctrl.pressed(PAD_BUTTON_OPTIONS)) {
            if (screens.depth() == 1) running = false;
            else screens.pop();
        }

        screens.update();
        gfx.clear();
        screens.render();
        gfx.present();
    }

    // Cleanup
    db.save("/data/NEBULAHUB/db.json");
    // No SDL_ttf subsystem was initialized.
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
