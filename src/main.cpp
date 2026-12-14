#include "gui.hpp"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <filesystem>
#include <utility>
#include <vector>

void loadCyrillicFont(float fontSize = 18.0f);

namespace {
bool handleEvent(const SDL_Event& event, SDL_Window* window, bool& running,
                 std::vector<std::filesystem::path>& droppedBatch) {
    ImGui_ImplSDL3_ProcessEvent(&event);

    if (event.type == SDL_EVENT_QUIT) {
        running = false;
        return true;
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
        event.window.windowID == SDL_GetWindowID(window)) {
        running = false;
        return true;
    }
    if (event.type == SDL_EVENT_DROP_FILE && event.drop.data != nullptr) {
        droppedBatch.emplace_back(event.drop.data);
        return true;
    }
    return event.type == SDL_EVENT_MOUSE_MOTION ||
           event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
           event.type == SDL_EVENT_MOUSE_WHEEL ||
           event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
           event.type == SDL_EVENT_TEXT_INPUT ||
           event.type == SDL_EVENT_WINDOW_EXPOSED ||
           event.type == SDL_EVENT_WINDOW_RESIZED ||
           event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
           event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
           event.type == SDL_EVENT_WINDOW_FOCUS_LOST;
}
}  // namespace

int main(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window =
        SDL_CreateWindow("RQ Counter",
                         1100,
                         700,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer error: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    loadCyrillicFont(18.0f);

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    std::vector<std::filesystem::path> initialPaths;
    initialPaths.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i) {
        initialPaths.emplace_back(argv[i]);
    }

    AppGui app(std::move(initialPaths));
    std::vector<std::filesystem::path> droppedBatch;
    bool running = true;
    bool needsRedraw = true;

    while (running) {
        droppedBatch.clear();

        SDL_Event event;
        const int waitTimeoutMs = app.isParsing() ? 16 : 100;
        if (SDL_WaitEventTimeout(&event, waitTimeoutMs)) {
            if (handleEvent(event, window, running, droppedBatch)) {
                needsRedraw = true;
            }
            while (SDL_PollEvent(&event)) {
                if (handleEvent(event, window, running, droppedBatch)) {
                    needsRedraw = true;
                }
            }
        }

        if (!droppedBatch.empty()) {
            app.setFilePaths(droppedBatch);
            app.startParsing(droppedBatch);
            needsRedraw = true;
        }

        if (app.isParsing() || app.hasPendingUpdates() || io.WantCaptureMouse ||
            io.WantTextInput) {
            needsRedraw = true;
        }

        if (!running) {
            break;
        }

        if (!needsRedraw) {
            continue;
        }
        needsRedraw = false;

        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        app.renderFrame();

        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 25, 25, 30, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}