// steam_bridge.h
#pragma once

bool SteamBridge_Init();
void SteamBridge_Update();
void SteamBridge_UnlockAchievement(const char* achievementId);
void SteamBridge_Shutdown();
