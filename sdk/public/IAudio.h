#pragma once
#include <cstdint>

class IAudio {
public:
    virtual ~IAudio() = default;

    virtual bool Init() = 0;
    virtual bool Init(const char* gameRoot) = 0;
    virtual void Shutdown() = 0;

    // 返回 handle，0 = 失败
    virtual uint32_t PlaySfx(const char* path, float volume, bool loop) = 0;
    virtual void StopSfx(uint32_t handle) = 0;

    // 3D 音效
    virtual uint32_t Play3D(const char* path, const float pos[3],
                            float volume, bool loop) = 0;

    // 每帧更新监听器
    virtual void SetListener(const float pos[3], const float forward[3], const float up[3]) = 0;

    // 播放音效（自动加载并缓存）
    virtual uint32_t PlaySfxByPath(const char* path, const float pos[3], float volume, bool loop = false) = 0;
};