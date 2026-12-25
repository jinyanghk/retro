#include "IAudio.h"
#include "RetroAPI.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef __APPLE__
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#else
#include <AL/al.h>
#include <AL/alc.h>
#endif

#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"

class AudioSystem : public IAudio {
public:
    bool Init() override {
        g_device = alcOpenDevice(nullptr);
        if (!g_device) return false;

        g_context = alcCreateContext(g_device, nullptr);
        if (!g_context) return false;

        alcMakeContextCurrent(g_context);
        alGenSources(MAX_SOURCES, g_sourcePool);
        return true;
    }

    bool Init(const char* gameRoot) override {
        if (gameRoot) {
            m_rootDir = gameRoot;
            if (m_rootDir.back() != '/' && m_rootDir.back() != '\\') {
                m_rootDir += "/";
            }
            LoadSoundScripts();
        }
        return Init();
    }
    
    void Shutdown() override {
        alDeleteSources(MAX_SOURCES, g_sourcePool);
        if (g_context) alcDestroyContext(g_context);
        if (g_device) alcCloseDevice(g_device);
        m_soundCache.clear();
    }

    uint32_t PlaySfx(const char* path, float volume, bool loop) override {
        uint32_t buffer = GetOrLoadBuffer(path);
        if (buffer == 0) return 0;

        ALuint source = GetNextSource();
        alSourceStop(source);
        alSourcei(source, AL_BUFFER, buffer);
        alSourcei(source, AL_SOURCE_RELATIVE, AL_FALSE); // 默认 3D，如果要用 2D 可以改
        alSourcef(source, AL_GAIN, volume);
        alSourcei(source, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);
        alSourcePlay(source);
        return source; // 直接返回 source ID，作为 handle 给外部
    }

    void StopSfx(uint32_t handle) override {
        if (handle != 0) {
            alSourceStop(handle);
        }
    }

    uint32_t Play3D(const char* path, const float pos[3], float volume, bool loop) override {
        uint32_t buffer = GetOrLoadBuffer(path);
        if (buffer == 0) return 0;

        ALuint source = GetNextSource();
        alSourceStop(source);
        alSourcei(source, AL_BUFFER, buffer);
        alSourcei(source, AL_SOURCE_RELATIVE, AL_FALSE);

        alSource3f(source, AL_POSITION, pos[0], pos[1], pos[2]);
        alSource3f(source, AL_VELOCITY, 0.0f, 0.0f, 0.0f);
        
        alSourcef(source, AL_REFERENCE_DISTANCE, 100.0f);
        alSourcef(source, AL_MAX_DISTANCE, 2000.0f);
        alSourcef(source, AL_ROLLOFF_FACTOR, 1.0f);
        alSourcef(source, AL_GAIN, volume);
        alSourcei(source, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);
        
        alSourcePlay(source);
        return source;
    }

    void SetListener(const float pos[3], const float forward[3], const float up[3]) override {
        alListener3f(AL_POSITION, pos[0], pos[1], pos[2]);
        float orient[6] = {
            forward[0], forward[1], forward[2],
            up[0], up[1], up[2]
        };
        alListenerfv(AL_ORIENTATION, orient);
    }

    uint32_t PlaySfxByPath(const char* path, const float pos[3], float volume, bool loop) override {
        // 复用你现有的 Play3D 逻辑，它内部其实已经处理了 GetOrLoadBuffer
        return Play3D(path, pos, volume, loop); 
    }

private:

    uint32_t GetOrLoadBuffer(const char* path) {
        std::string fullPath = m_rootDir + path;
        auto it = m_soundCache.find(fullPath);
        if (it != m_soundCache.end()) return it->second;

        ALuint buffer = 0;

        // 1) soundscript 键查表
        std::string kl(path);
        std::transform(kl.begin(), kl.end(), kl.begin(), ::tolower);
        auto sit = m_soundScript.find(kl);
        if (sit != m_soundScript.end()) {
            buffer = LoadAudioToBuffer(sit->second);  // 内部剥 *# + 分派 WAV/MP3
            if (buffer != 0) {
                m_soundCache[fullPath] = buffer;
                return buffer;
            }
        }

        // 2) 回退：直接当路径（可能是 sound/ 相对或 gameRoot 相对）
        buffer = LoadAudioToBuffer(path);
        if (buffer != 0) {
            m_soundCache[fullPath] = buffer;
        }
        return buffer;
    }

    ALuint LoadAudioToBuffer(const std::string& rawPath) {
        std::string p = rawPath;

        // 剥 *# 前缀（Source 直接文件标记）
        if (p.size() >= 2 && p[0] == '*' && p[1] == '#') {
            p = p.substr(2);
        }

        // 拼 sound/ 前缀（如果还不是绝对路径）
        std::string full = p;
        if (full.find(':') == std::string::npos && full[0] != '/') {
            // 相对路径：先试 sound/ 下
            std::string withSound = m_rootDir + "sound/" + full;
            FILE* f = fopen(withSound.c_str(), "rb");
            if (f) { fclose(f); full = withSound; }
            else    { full = m_rootDir + full; }  // 回退 gameRoot 相对
        }

        // 按后缀分派
        std::string ext;
        size_t dot = full.find_last_of('.');
        if (dot != std::string::npos) {
            ext = full.substr(dot);
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        }

        if (ext == ".wav") {
            return LoadWavToBuffer(full);
        }
        if (ext == ".mp3") {
            return LoadMp3ToBuffer(full);  // 需要 dr_mp3
        }

        // 无后缀：先试 .wav
        ALuint buf = LoadWavToBuffer(full);
        if (buf != 0) return buf;
        return LoadMp3ToBuffer(full);
    }

    ALuint LoadMp3ToBuffer(const std::string& path) {
        drmp3 mp3;
        if (!drmp3_init_file(&mp3, path.c_str(), nullptr)) {
            printf("[Audio] Failed to load MP3: %s\n", path.c_str());
            return 0;
        }

        drmp3_uint64 totalFrames = drmp3_get_pcm_frame_count(&mp3);
        if (totalFrames == 0) {
            drmp3_uninit(&mp3);
            return 0;
        }

        // dr_mp3 解码到 float，再转 int16（OpenAL AL_FORMAT_STEREO16）
        std::vector<float> f32(totalFrames * mp3.channels);
        drmp3_uint64 read = drmp3_read_pcm_frames_f32(&mp3, totalFrames, f32.data());
        unsigned channels = mp3.channels;
        unsigned sampleRate = mp3.sampleRate;
        drmp3_uninit(&mp3);

        if (read == 0) return 0;

        std::vector<int16_t> s16(totalFrames * channels);
        for (size_t i = 0; i < s16.size(); ++i) {
            float v = f32[i];
            if (v >  1.0f) v =  1.0f;
            if (v < -1.0f) v = -1.0f;
            s16[i] = (int16_t)(v * 32767.0f);
        }

        ALenum format = (channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
        ALuint buffer;
        alGenBuffers(1, &buffer);
        alBufferData(buffer, format, s16.data(),
                    (ALsizei)(s16.size() * sizeof(int16_t)), sampleRate);
        return buffer;
    }

    ALuint GetNextSource() {
        ALuint source = g_sourcePool[g_nextSourceIndex];
        g_nextSourceIndex = (g_nextSourceIndex + 1) % MAX_SOURCES;
        return source;
    }

    ALuint LoadWavToBuffer(const std::string& path) {
        drwav wav;
        if (!drwav_init_file(&wav, path.c_str(), nullptr)) {
            printf("[Audio] Failed to load WAV: %s\n", path.c_str());
            return 0;
        }

        ALenum format = 0;
        if (wav.channels == 1) format = (wav.bitsPerSample == 8) ? AL_FORMAT_MONO8 : AL_FORMAT_MONO16;
        else if (wav.channels == 2) format = (wav.bitsPerSample == 8) ? AL_FORMAT_STEREO8 : AL_FORMAT_STEREO16;
        else {
            drwav_uninit(&wav);
            return 0;
        }

        drwav_uint64 totalFrames = wav.totalPCMFrameCount;
        size_t bytesPerFrame = wav.channels * (wav.bitsPerSample / 8);
        std::vector<uint8_t> pcmData(totalFrames * bytesPerFrame);
        
        drwav_uint64 framesRead = drwav_read_pcm_frames(&wav, totalFrames, pcmData.data());
        drwav_uninit(&wav);

        if (framesRead == 0) return 0;

        ALuint buffer;
        alGenBuffers(1, &buffer);
        alBufferData(buffer, format, pcmData.data(), (ALsizei)(framesRead * bytesPerFrame), wav.sampleRate);
        return buffer;
    }

    void LoadSoundScripts() {
        namespace fs = std::filesystem;
        std::string scriptDir = m_rootDir + "scripts/";
        if (!fs::exists(scriptDir)) {
            printf("[Audio] No scripts dir: %s\n", scriptDir.c_str());
            return;
        }

        for (auto& entry : fs::directory_iterator(scriptDir)) {
            if (!entry.is_regular_file()) continue;
            auto ext = entry.path().extension().string();
            if (ext != ".txt") continue;
            ParseSoundScriptFile(entry.path().string());
        }
        printf("[Audio] Loaded %zu soundscript entries\n", m_soundScript.size());
    }

    // 极简 VDF 解析：只关心 "key" { ... "wave" "path" ... } 和 "key" { "rndwave" { ... } }
    void ParseSoundScriptFile(const std::string& path) {
        std::ifstream f(path);
        if (!f) return;
        std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

        // 简单 tokenizer：跳过 // 注释和空白，识别 "..." 和 { }
        std::vector<std::string> tokens;
        size_t i = 0, n = content.size();
        while (i < n) {
            char c = content[i];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++i; continue; }
            if (c == '/' && i + 1 < n && content[i+1] == '/') {
                while (i < n && content[i] != '\n') ++i;
                continue;
            }
            if (c == '{' || c == '}') { tokens.emplace_back(1, c); ++i; continue; }
            if (c == '"') {
                ++i;
                std::string s;
                while (i < n && content[i] != '"') {
                    if (content[i] == '\\' && i + 1 < n) { s += content[i+1]; i += 2; }
                    else { s += content[i]; ++i; }
                }
                ++i; // 跳过结束引号
                tokens.push_back(std::move(s));
                continue;
            }
            ++i; // 未识别字符，跳过
        }

        // 递归解析：顶层每个 "key" { ... } 是一个 soundscript 条目
        size_t p = 0;
        auto parseBlock = [&](auto& self, std::string* outWave, bool inRndWave) -> void {
            // 该 block 的 tokens 直到对应 '}'，收集 "wave" 的值
            std::string pendingKey;
            while (p < tokens.size()) {
                const std::string& t = tokens[p];
                if (t == "}") { ++p; return; }
                if (t == "{") {
                    // 嵌套块（rndwave / soundlevel 等），递归
                    ++p;
                    bool isRnd = (pendingKey == "rndwave");
                    self(self, outWave, isRnd || inRndWave);
                    pendingKey.clear();
                    continue;
                }
                // 普通 token：key 或 value
                if (pendingKey.empty()) {
                    pendingKey = t;
                    ++p;
                } else {
                    // pendingKey 是 key，t 是 value
                    if (pendingKey == "wave" && outWave && outWave->empty()) {
                        *outWave = t;
                    }
                    pendingKey.clear();
                    ++p;
                }
            }
        };

        while (p < tokens.size()) {
            if (tokens[p] == "}" || tokens[p] == "{") { ++p; continue; }
            std::string key = tokens[p++];
            if (p >= tokens.size() || tokens[p] != "{") continue;
            ++p; // 跳过 '{'
            std::string wave;
            parseBlock(parseBlock, &wave, false);
            if (!wave.empty()) {
                // 统一成小写 key，去掉可能的前导 /
                std::string k = key;
                std::transform(k.begin(), k.end(), k.begin(), ::tolower);
                if (!wave.empty() && wave[0] == '/') wave.erase(0, 1);
                m_soundScript[k] = wave;
            }
        }
    }

    ALCdevice*  g_device  = nullptr;
    ALCcontext* g_context = nullptr;
    
    static const int MAX_SOURCES = 32;
    ALuint g_sourcePool[MAX_SOURCES];
    int g_nextSourceIndex = 0;
    
    std::unordered_map<std::string, ALuint> m_soundCache;
    std::string m_rootDir;

    std::unordered_map<std::string, std::string> m_soundScript;  // key -> wave (相对 sound/)
};

extern "C" RETRO_API IAudio* CreateAudio() { return new AudioSystem(); }
extern "C" RETRO_API void DestroyAudio(IAudio* p) { delete p; }