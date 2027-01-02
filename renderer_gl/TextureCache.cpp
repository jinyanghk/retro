// src/renderer/TextureCache.cpp
#include "TextureCache.h"
#include <GL/glew.h>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <iostream>
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>
#include <cctype>
#include <glm/glm.hpp>
#include "tinyexr.h"

std::unordered_map<std::string, unsigned int> TextureCache::s_cache;
static std::string g_textureRoot;

// 👇 内置的路径解析器（替代旧的 FileSystem::ResolveMaterial）
static std::string ResolvePath(const std::string& materialName) {
    std::string lowerMat = materialName;
    std::transform(lowerMat.begin(), lowerMat.end(), lowerMat.begin(), ::tolower);
    std::replace(lowerMat.begin(), lowerMat.end(), '\\', '/');

    auto endsWith = [](const std::string& s, const std::string& suf) {
        return s.size() >= suf.size() &&
               s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
    };

    if (endsWith(lowerMat, ".png") || endsWith(lowerMat, ".tga") ||
        endsWith(lowerMat, ".dds") || endsWith(lowerMat, ".exr") ||
        endsWith(lowerMat, ".hdr")) {
        return g_textureRoot + "materials/" + lowerMat;
    }
    return g_textureRoot + "materials/" + lowerMat + ".png";
}

void TextureCache::Init() {
    s_cache.clear();
}

void TextureCache::Shutdown() {
    for (auto& kv : s_cache) {
        if (kv.second) glDeleteTextures(1, &kv.second);
    }
    s_cache.clear();
}

static unsigned int MakeCheckerTexture(const std::string& name) {
    // ... 保持原样不变 ...
    uint32_t hash = 0;
    for (char c : name) hash = hash * 131 + (uint8_t)c;
    glm::vec3 base(0.55f, 0.50f, 0.42f);

    const int SZ = 64;
    std::vector<uint8_t> pix(SZ * SZ * 4);
    for (int y = 0; y < SZ; ++y) {
        for (int x = 0; x < SZ; ++x) {
            bool checker = ((x / 16) + (y / 16)) & 1;
            float k = checker ? 1.0f : 0.82f;
            int idx = (y * SZ + x) * 4;
            pix[idx+0] = (uint8_t)(base.r * k * 255);
            pix[idx+1] = (uint8_t)(base.g * k * 255);
            pix[idx+2] = (uint8_t)(base.b * k * 255);
            pix[idx+3] = 255;
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SZ, SZ, 0, GL_RGBA, GL_UNSIGNED_BYTE, pix.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return tex;
}

static bool LoadExrRGBAF(const std::string& path, int& w, int& h, std::vector<float>& out) {
    float* rgba = nullptr;
    int ew = 0, eh = 0;
    const char* err = nullptr;
    int ret = LoadEXR(&rgba, &ew, &eh, path.c_str(), &err);
    if (ret != TINYEXR_SUCCESS) {
        if (err) { fprintf(stderr, "[TextureCache] EXR error %s: %s\n", path.c_str(), err); FreeEXRErrorMessage(err); }
        return false;
    }
    w = ew; h = eh;
    out.assign(rgba, rgba + (size_t)w * h * 4);
    free(rgba);
    return true;
}

unsigned int TextureCache::GetTexture(const std::string& materialName) {
    auto it = s_cache.find(materialName);
    if (it != s_cache.end()) return it->second;

    std::string path = ResolvePath(materialName);

    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &channels, 4);

    GLuint tex = 0;
    if (pixels) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        stbi_image_free(pixels);
    } else {
        tex = MakeCheckerTexture(materialName);
    }

    s_cache[materialName] = tex;
    return tex;
}

GLuint TextureCache::GetCubemap(const std::vector<std::string>& faces) {
    if (faces.size() != 6) return 0;

    auto endsWith = [](const std::string& s, const char* suf) {
        size_t n = strlen(suf);
        if (s.size() < n) return false;
        for (size_t i = 0; i < n; ++i) {
            if (std::tolower((unsigned char)s[s.size() - n + i]) !=
                std::tolower((unsigned char)suf[i])) return false;
        }
        return true;
    };
    bool isExr = endsWith(faces[0], ".exr");
    bool isHdr = endsWith(faces[0], ".hdr");

    if (isExr || isHdr) {
        for (int i = 0; i < 6; ++i) {
            std::string full = ResolvePath(faces[i]);
            FILE* f = fopen(full.c_str(), "rb");
            if (!f) {
                fprintf(stderr, "[TextureCache] Missing cubemap face: %s\n", full.c_str());
                return 0;
            }
            fclose(f);
        }
    }

    std::vector<std::vector<float>> faceData(6);
    std::vector<int> faceW(6, 0), faceH(6, 0);
    int maxW = 0, maxH = 0;

    for (int i = 0; i < 6; ++i) {
        std::string full = ResolvePath(faces[i]);
        if (isExr) {
            int w = 0, h = 0;
            std::vector<float> rgba;
            if (!LoadExrRGBAF(full, w, h, rgba)) return 0;
            faceW[i] = w; faceH[i] = h;
            faceData[i] = std::move(rgba);
        } else {
            int w = 0, h = 0, ch = 0;
            stbi_set_flip_vertically_on_load(false);
            unsigned char* px = stbi_load(full.c_str(), &w, &h, &ch, 4);
            if (!px) {
                fprintf(stderr, "[TextureCache] Failed to load cubemap face: %s\n", full.c_str());
                return 0;
            }
            faceW[i] = w; faceH[i] = h;
            std::vector<float>& dst = faceData[i];
            dst.resize((size_t)w * h * 4);
            for (size_t k = 0; k < (size_t)w * h * 4; ++k)
                dst[k] = px[k] / 255.0f;
            stbi_image_free(px);
        }
        maxW = std::max(maxW, faceW[i]);
        maxH = std::max(maxH, faceH[i]);
    }

    // GL cubemap 要求所有面同尺寸且正方形
    int side = std::max(maxW, maxH);

    auto resizeNearest = [](const std::vector<float>& src, int sw, int sh,
                            std::vector<float>& dst, int dw, int dh) {
        dst.resize((size_t)dw * dh * 4);
        for (int y = 0; y < dh; ++y) {
            int sy = (int)((float)y / dh * sh);
            if (sy >= sh) sy = sh - 1;
            for (int x = 0; x < dw; ++x) {
                int sx = (int)((float)x / dw * sw);
                if (sx >= sw) sx = sw - 1;
                const float* sp = &src[((size_t)sy * sw + sx) * 4];
                float* dp = &dst[((size_t)y * dw + x) * 4];
                dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
            }
        }
    };

    for (int i = 0; i < 6; ++i) {
        if (faceW[i] != side || faceH[i] != side) {
            std::vector<float> resized;
            resizeNearest(faceData[i], faceW[i], faceH[i], resized, side, side);
            faceData[i] = std::move(resized);
            faceW[i] = faceH[i] = side;
        }
    }

    printf("[TextureCache] GetCubemap: side=%d isExr=%d\n", side, (int)isExr);

    while (glGetError() != GL_NO_ERROR) {}

    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (tex == 0) { fprintf(stderr, "[TextureCache] glGenTextures failed\n"); return 0; }
    glBindTexture(GL_TEXTURE_CUBE_MAP, tex);

    bool useHdr = (isExr || isHdr);
    GLenum internalFormat = useHdr ? GL_RGBA16F : GL_RGBA8;

    for (int i = 0; i < 6; ++i) {
        if (useHdr) {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, internalFormat,
                         side, side, 0, GL_RGBA, GL_FLOAT, faceData[i].data());
        } else {
            std::vector<unsigned char> u8((size_t)side * side * 4);
            for (size_t k = 0; k < u8.size(); ++k) {
                float v = faceData[i][k] * 255.0f;
                if (v < 0.0f) v = 0.0f;
                if (v > 255.0f) v = 255.0f;
                u8[k] = (unsigned char)v;
            }
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, internalFormat,
                         side, side, 0, GL_RGBA, GL_UNSIGNED_BYTE, u8.data());
        }
        GLenum e = glGetError();
        if (e != GL_NO_ERROR)
            printf("[TextureCache] glTexImage2D face %d (%dx%d fmt=0x%x) err=0x%x\n",
                   i, side, side, internalFormat, e);
    }

    auto setParam = [&](GLenum pname, GLint val, const char* name) {
        glTexParameteri(GL_TEXTURE_CUBE_MAP, pname, val);
        GLenum e = glGetError();
        if (e != GL_NO_ERROR) printf("[TextureCache] glTexParameteri %s err=0x%x\n", name, e);
    };
    setParam(GL_TEXTURE_MIN_FILTER, GL_LINEAR, "MIN_FILTER");
    setParam(GL_TEXTURE_MAG_FILTER, GL_LINEAR, "MAG_FILTER");
    setParam(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE, "WRAP_S");
    setParam(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE, "WRAP_T");
    setParam(GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE, "WRAP_R");

    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    return tex;
}

void SetTextureCacheRoot(const char* root) {
    if (root) g_textureRoot = root;
}

unsigned int TextureCache::GetTextureByPath(const std::string& fullPath) {
    auto it = s_cache.find(fullPath);
    if (it != s_cache.end()) return it->second;

    std::string cleanRel = fullPath;
    std::replace(cleanRel.begin(), cleanRel.end(), '\\', '/');

    if (g_textureRoot.empty() || cleanRel.find(g_textureRoot) != 0) {
        std::transform(cleanRel.begin(), cleanRel.end(), cleanRel.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    } else {
        std::string tail = cleanRel.substr(g_textureRoot.size());
        std::transform(tail.begin(), tail.end(), tail.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        cleanRel = g_textureRoot + tail;
    }

    std::string realPath = cleanRel;
    if (!g_textureRoot.empty() && realPath.find(g_textureRoot) != 0) {
        realPath = g_textureRoot + cleanRel;
    }

    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* pixels = stbi_load(realPath.c_str(), &w, &h, &channels, 4);

    GLuint tex = 0;
    if (pixels) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        stbi_image_free(pixels);
        //std::cout << "[TextureCache] Loaded model texture: " << realPath << std::endl;
    } else {
        std::cerr << "[TextureCache] Failed to load model texture: " << realPath << std::endl;
        tex = MakeCheckerTexture(fullPath);
    }

    s_cache[fullPath] = tex;
    return tex;
}