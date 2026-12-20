#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <wrl/client.h>
#include <d3d11.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <assimp/scene.h> // 保证 aiScene 可见

struct Vertex {
    glm::vec3 position;
    glm::vec2 uv;
    glm::ivec4 boneIDs;
    glm::vec4 weights;
    glm::vec3 normal;       
    glm::vec3 tangent;      
    glm::vec3 bitangent;    
};

struct Mesh {
    unsigned int VAO = 0, VBO = 0, EBO = 0;
    unsigned int indexCount = 0;
    unsigned int textureID = 0;
    unsigned int normalMapID = 0;  
};

struct BoneInfo {
    int id;
    glm::mat4 offset;
};

struct KeyPosition { float time; glm::vec3 value; };
struct KeyRotation { float time; glm::quat value; };
struct KeyScale    { float time; glm::vec3 value; };

struct BoneAnimation {
    std::string name;
    std::vector<KeyPosition> positions;
    std::vector<KeyRotation> rotations;
    std::vector<KeyScale>    scales;
};

struct Animation {
    std::string name;
    float duration;
    std::vector<BoneAnimation> boneAnimations;
};


struct Dx11Mesh {
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb;
    Microsoft::WRL::ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    ID3D11ShaderResourceView* tex = nullptr;
    ID3D11ShaderResourceView* normalMap = nullptr;
};

struct Dx11ModelData {
    std::vector<Dx11Mesh> meshes;
    const aiScene* scene = nullptr;
};

class Dx11ModelLoader {
public:
    static void Init(ID3D11Device* device, ID3D11DeviceContext* context);
    static void Shutdown();

    // 和 GL 版 ModelLoader::LoadModel 同签名（boneMap/boneCounter/anims 是输入输出）
    static Dx11ModelData LoadModel(const std::string& path,
                                   std::unordered_map<std::string, BoneInfo>& boneMap,
                                   int& boneCounter,
                                   std::vector<Animation>& outAnimations);

    static std::vector<Dx11Mesh> LoadStaticModel(const std::string& path);

private:
    static Microsoft::WRL::ComPtr<ID3D11Device>        s_device;
    static Microsoft::WRL::ComPtr<ID3D11DeviceContext> s_context;
};