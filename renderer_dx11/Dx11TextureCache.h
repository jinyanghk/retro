#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <wrl/client.h>
#include <d3d11.h>

class Dx11TextureCache {
public:
    static void Init(ID3D11Device* device, ID3D11DeviceContext* context);
    static void Shutdown();
    static void SetRoot(const char* root);

    static ID3D11ShaderResourceView* GetTexture(const std::string& materialName);
    static ID3D11ShaderResourceView* GetTextureByPath(const std::string& fullPath);
    static ID3D11ShaderResourceView* GetCubemap(const std::vector<std::string>& facePaths); // 可选，P3

private:
    static ID3D11ShaderResourceView* CreateFromPixels(const unsigned char* pixels, int w, int h);
    static ID3D11ShaderResourceView* MakeChecker(const std::string& name);

    static Microsoft::WRL::ComPtr<ID3D11Device>        s_device;
    static Microsoft::WRL::ComPtr<ID3D11DeviceContext> s_context;
    static std::unordered_map<std::string, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> s_cache;
    static std::string s_root;
};