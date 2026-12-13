#pragma once

#ifdef _MSC_VER
#include "SDL.h"
#else
#include <SDL2/SDL.h>
#endif

void InitImGuiBackend(SDL_Window* window, SDL_GLContext glContext);
void ShutdownImGuiBackend();
void BeginImGuiFrame();
void EndImGuiFrame();
void ProcessImGuiEvent(void* nativeEvent);