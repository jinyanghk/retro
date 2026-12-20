#include "Dx11TextureCache.h"
#include <d3d11.h>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <vector>

Microsoft::WRL::ComPtr<ID3D11Device>        Dx11TextureCache::s_device;
Microsoft::WRL::ComPtr<ID3D11DeviceContext> Dx11TextureCache::s_context;
std::unordered_map<std::string, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> Dx11TextureCache::s_cache;
std::string Dx11TextureCache::s_root;

static std::string ResolveMatPath(const std::string& materialName, const std::string& root) {
    std::string lowerMat = materialName;
    std::transform(lowerMat.begin(), lowerMat.end(), lowerMat.begin(), ::tolower);
    std::replace(lowerMat.begin(), lowerMat.end(), '\\', '/');
    if (lowerMat.find(".png") != std::string::npos ||
        lowerMat.find(".tga") != std::string::npos ||
        lowerMat.find(".dds") != std::string::npos) {
        return root + "materials/" + lowerMat;
    }
    return root + "materials/" + lowerMat + ".png";
}

void Dx11TextureCache::Init(ID3D11Device* device, ID3D11DeviceContext* context) {
    s_device = device;
    s_context = context;
    s_cache.clear();
}

void Dx11TextureCache::Shutdown() {
    s_cache.clear();
    s_context.Reset();
    s_device.Reset();
}

void Dx11TextureCache::SetRoot(const char* root) {
    if (root) s_root = root;
}

ID3D11ShaderResourceView* Dx11TextureCache::CreateFromPixels(const unsigned char* pixels, int w, int h) {
    if (!s_device || !pixels || w <= 0 || h <= 0) return nullptr;

    D3D11_TEXTURE2D_DESC td{};
    td.Width = w; td.Height = h;
    td.MipLevels = 0;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    // 不传初始数据，先建空纹理
    if (FAILED(s_device->CreateTexture2D(&td, nullptr, &tex))) return nullptr;

    // 用 UpdateSubresource 填 mip 0
    s_context->UpdateSubresource(tex.Get(), 0, nullptr, pixels, w * 4, 0);

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = td.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = -1;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(s_device->CreateShaderResourceView(tex.Get(), &srvDesc, &srv))) return nullptr;

    s_context->GenerateMips(srv.Get());
    return srv.Detach();
}

ID3D11ShaderResourceView* Dx11TextureCache::MakeChecker(const std::string& name) {
    uint32_t hash = 0;
    for (char c : name) hash = hash * 131 + (uint8_t)c;
    float r = 0.55f, g = 0.50f, b = 0.42f;
    const int SZ = 64;
    std::vector<uint8_t> pix(SZ * SZ * 4);
    for (int y = 0; y < SZ; ++y)
        for (int x = 0; x < SZ; ++x) {
            bool checker = ((x / 16) + (y / 16)) & 1;
            float k = checker ? 1.0f : 0.82f;
            int idx = (y * SZ + x) * 4;
            pix[idx + 0] = (uint8_t)(r * k * 255);
            pix[idx + 1] = (uint8_t)(g * k * 255);
            pix[idx + 2] = (uint8_t)(b * k * 255);
            pix[idx + 3] = 255;
        }
    return CreateFromPixels(pix.data(), SZ, SZ);
}

ID3D11ShaderResourceView* Dx11TextureCache::GetTexture(const std::string& materialName) {
    auto it = s_cache.find(materialName);
    if (it != s_cache.end()) return it->second.Get();

    std::string path = ResolveMatPath(materialName, s_root);
     
    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load(false);   // DX11 纹理坐标 v 向下？GL 版 flip=true；先 false，如果上下颠倒改 true
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &ch, 4);

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    if (pixels) {
        srv.Attach(CreateFromPixels(pixels, w, h));
        stbi_image_free(pixels);
    }
    if (!srv) {
        std::cerr << "[Dx11TextureCache] Failed: " << path << "\n";
        srv.Attach(MakeChecker(materialName));
    }
    s_cache[materialName] = srv;
    return srv.Get();
}

ID3D11ShaderResourceView* Dx11TextureCache::GetTextureByPath(const std::string& fullPath) {
    auto it = s_cache.find(fullPath);
    if (it != s_cache.end()) return it->second.Get();

    std::string cleanRel = fullPath;
    std::replace(cleanRel.begin(), cleanRel.end(), '\\', '/');
    std::string realPath = cleanRel;
    if (!s_root.empty() && realPath.find(s_root) != 0) {
        realPath = s_root + cleanRel;
    }

    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load(false);
    unsigned char* pixels = stbi_load(realPath.c_str(), &w, &h, &ch, 4);

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    if (pixels) {
        srv.Attach(CreateFromPixels(pixels, w, h));
        stbi_image_free(pixels);
    }
    if (!srv) {
        std::cerr << "[Dx11TextureCache] Failed: " << realPath << "\n";
        srv.Attach(MakeChecker(fullPath));
    }
    s_cache[fullPath] = srv;
    return srv.Get();
}