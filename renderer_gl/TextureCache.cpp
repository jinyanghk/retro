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

std::unordered_map<std::string, unsigned int> TextureCache::s_cache;
static std::string g_textureRoot;

// 👇 内置的路径解析器（替代旧的 FileSystem::ResolveMaterial）
static std::string ResolvePath(const std::string& materialName) {
    std::string lowerMat = materialName;
    std::transform(lowerMat.begin(), lowerMat.end(), lowerMat.begin(), ::tolower);
    std::replace(lowerMat.begin(), lowerMat.end(), '\\', '/');


    if (lowerMat.find(".png") != std::string::npos || 
        lowerMat.find(".tga") != std::string::npos || 
        lowerMat.find(".dds") != std::string::npos) {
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

unsigned int TextureCache::GetCubemap(const std::vector<std::string>& facePaths) {
    std::string cacheKey = "cubemap:" + facePaths[0];
    if (s_cache.find(cacheKey) != s_cache.end()) return s_cache[cacheKey];

    GLuint texID;
    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_CUBE_MAP, texID);

    int width, height, nrChannels;
    stbi_set_flip_vertically_on_load(false);
    for (unsigned int i = 0; i < facePaths.size(); ++i) {
        // 👇 修正这里
        std::string fullPath = ResolvePath(facePaths[i]);
        unsigned char* data = stbi_load(fullPath.c_str(), &width, &height, &nrChannels, 4);
        if (data) {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            stbi_image_free(data);
        } else {
            std::cerr << "[TextureCache] Cubemap face failed: " << fullPath << std::endl;
        }
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    s_cache[cacheKey] = texID;
    return texID;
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