#pragma once
#ifdef __APPLE__
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#else
#include <AL/al.h>
#include <AL/alc.h>
#endif
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include <unordered_map>

#include "AssetExport.h"

struct ASSET_API AudioAssets {
    // 音效缓存池：路径 -> ALuint
    std::unordered_map<std::string, ALuint> soundCache;
};

// 初始化 OpenAL 设备与上下文，并加载所有音效
ASSET_API void InitAudio(AudioAssets& audio);

// 释放 Buffer 和 OpenAL 上下文
ASSET_API void ShutdownAudio(AudioAssets& audio);

// 3D 音效播放（带位置、距离衰减）
ASSET_API void Play3D(ALuint buffer, const glm::vec3& pos, float volume = 1.0f, bool loop = false);

// 更新监听器（玩家位置与朝向），每帧调用
ASSET_API void UpdateListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up);

// 用于环境音等非定位音效（绑定一个固定源）
ASSET_API void Play2D(ALuint buffer, float volume = 1.0f, bool loop = false);

extern ASSET_API AudioAssets* g_pGlobalAudio;

// 新增通用加载接口
ASSET_API ALuint LoadSound(const std::string& path);
ASSET_API void Play3DByPath(const std::string& path, const glm::vec3& pos, float volume = 1.0f);