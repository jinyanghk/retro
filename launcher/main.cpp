#include <iostream>
#include <SDL2/SDL.h>

int main(int argc, char* argv[]) {
    // 初始化 SDL（先让它能过编译）
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "SDL Init failed: " << SDL_GetError() << "\n";
        return 1;
    }
    
    std::cout << "Launcher stub running!\n";
    
    SDL_Quit();
    return 0;
}