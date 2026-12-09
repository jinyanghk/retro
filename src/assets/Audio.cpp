#include "Audio.h"
#include <cstdio>
#include <iostream>

#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

AudioAssets* g_pGlobalAudio = nullptr;
static ALCdevice* g_device = nullptr;
static ALCcontext* g_context = nullptr;

// Source 池：防止高频率开枪导致声音卡顿或耗尽硬件源
static const int MAX_SOURCES = 32;
static ALuint g_sourcePool[MAX_SOURCES];
static int g_nextSourceIndex = 0;

// 辅助函数：加载 WAV 到 OpenAL Buffer
static ALuint LoadWavToBuffer(const std::string& path) {
    drwav wav;
    if (!drwav_init_file(&wav, path.c_str(), nullptr)) {
        printf("[Audio] Failed to load WAV: %s\n", path.c_str());
        return 0;
    }

    // 确定 OpenAL 格式
    ALenum format = 0;
    if (wav.channels == 1) {
        format = (wav.bitsPerSample == 8) ? AL_FORMAT_MONO8 : AL_FORMAT_MONO16;
    } else if (wav.channels == 2) {
        format = (wav.bitsPerSample == 8) ? AL_FORMAT_STEREO8 : AL_FORMAT_STEREO16;
    } else {
        printf("[Audio] Unsupported channel count: %d\n", wav.channels);
        drwav_uninit(&wav);
        return 0;
    }

    // 👈 关键修复：分配缓冲区，读取 PCM 数据
    // 计算所需字节数
    drwav_uint64 totalFrames = wav.totalPCMFrameCount;
    size_t bytesPerFrame = wav.channels * (wav.bitsPerSample / 8);
    std::vector<uint8_t> pcmData(totalFrames * bytesPerFrame);
    
    // 一次性读取所有数据
    drwav_uint64 framesRead = drwav_read_pcm_frames(&wav, totalFrames, pcmData.data());
    drwav_uninit(&wav);

    if (framesRead == 0) {
        printf("[Audio] Failed to read PCM data: %s\n", path.c_str());
        return 0;
    }

    ALuint buffer;
    alGenBuffers(1, &buffer);
    
    // 传给 OpenAL
    ALsizei sizeInBytes = (ALsizei)(framesRead * bytesPerFrame);
    alBufferData(buffer, format, pcmData.data(), sizeInBytes, wav.sampleRate);
    
    return buffer;
}

void InitAudio(AudioAssets& audio) {
    g_pGlobalAudio = &audio;

    // 1. 初始化设备与上下文
    g_device = alcOpenDevice(nullptr);
    if (!g_device) {
        printf("[Audio] Failed to open OpenAL device\n");
        return;
    }
    g_context = alcCreateContext(g_device, nullptr);
    if (!g_context) {
        printf("[Audio] Failed to create OpenAL context\n");
        alcCloseDevice(g_device);
        return;
    }
    alcMakeContextCurrent(g_context);

    // 2. 初始化 Source 池
    alGenSources(MAX_SOURCES, g_sourcePool);
}

void Play3D(ALuint buffer, const glm::vec3& pos, float volume, bool loop) {
    if (!buffer) return;

    // 从池中取一个 Source
    ALuint source = g_sourcePool[g_nextSourceIndex];
    g_nextSourceIndex = (g_nextSourceIndex + 1) % MAX_SOURCES;

    // 停止可能正在播放的旧声音并重置属性
    alSourceStop(source);
    alSourcei(source, AL_BUFFER, buffer);
    
    // 设置 3D 位置与速度
    alSource3f(source, AL_POSITION, pos.x, pos.y, pos.z);
    alSource3f(source, AL_VELOCITY, 0.0f, 0.0f, 0.0f);
    
    // 距离衰减参数（HL2 的枪声大概在 2000 单位外听不见）
    alSourcef(source, AL_REFERENCE_DISTANCE, 100.0f);
    alSourcef(source, AL_MAX_DISTANCE, 2000.0f);
    alSourcef(source, AL_ROLLOFF_FACTOR, 1.0f);
    
    // 音量与循环
    alSourcef(source, AL_GAIN, volume);
    alSourcei(source, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);
    
    alSourcePlay(source);
}

void Play2D(ALuint buffer, float volume, bool loop) {
    if (!buffer) return;
    
    // 2D 音效（比如 UI 或环境音）直接绑定到 Listener 位置
    ALuint source = g_sourcePool[g_nextSourceIndex];
    g_nextSourceIndex = (g_nextSourceIndex + 1) % MAX_SOURCES;

    alSourceStop(source);
    alSourcei(source, AL_BUFFER, buffer);
    alSourcei(source, AL_SOURCE_RELATIVE, AL_TRUE); // 相对监听器
    alSource3f(source, AL_POSITION, 0.0f, 0.0f, 0.0f);
    alSourcef(source, AL_GAIN, volume);
    alSourcei(source, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);
    
    alSourcePlay(source);
}

void UpdateListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up) {
    alListener3f(AL_POSITION, pos.x, pos.y, pos.z);
    
    float orient[6] = {
        forward.x, forward.y, forward.z,
        up.x, up.y, up.z
    };
    alListenerfv(AL_ORIENTATION, orient);
}

void ShutdownAudio(AudioAssets& audio) {
    // 删除 Source 池
    alDeleteSources(MAX_SOURCES, g_sourcePool);
    
    // 销毁上下文与设备
    alcMakeContextCurrent(nullptr);
    if (g_context) alcDestroyContext(g_context);
    if (g_device) alcCloseDevice(g_device);
}

// Audio.cpp
ALuint LoadSound(const std::string& path) {
    if (!g_pGlobalAudio) return 0;
    auto it = g_pGlobalAudio->soundCache.find(path);
    if (it != g_pGlobalAudio->soundCache.end()) return it->second;

    ALuint buffer = LoadWavToBuffer(path);
    if (buffer != 0) {
        g_pGlobalAudio->soundCache[path] = buffer;
    } else {
        printf("[Audio] Failed to load sound: %s\n", path.c_str());
    }
    return buffer;
}

void Play3DByPath(const std::string& path, const glm::vec3& pos, float volume) {
    ALuint buf = LoadSound(path);
    if (buf != 0) {
        Play3D(buf, pos, volume); // 复用你之前的 Play3D
    }
}