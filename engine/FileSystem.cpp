#include "IFileSystem.h"
#include "RetroAPI.h"
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <iostream>

class FileSystemImpl : public IFileSystem {
public:
    bool Init(const char* gameRoot) override {
        m_baseDir = gameRoot ? gameRoot : "";
        if (!m_baseDir.empty() && m_baseDir.back() != '/' && m_baseDir.back() != '\\') {
            m_baseDir += "/";
        }
        std::cout << "[FileSystem] Initialized at: " << m_baseDir << std::endl;
        return true;
    }

    void Shutdown() override {
        m_baseDir.clear();
        m_fileBuffer.clear();
    }

    const char* ReadFile(const char* relPath, uint32_t* outSize) override {
        std::ifstream f(m_baseDir + relPath, std::ios::binary);
        if (!f.is_open()) {
            if (outSize) *outSize = 0;
            return nullptr;
        }

        m_fileBuffer.assign((std::istreambuf_iterator<char>(f)),
                            std::istreambuf_iterator<char>());

        // 👇 不要把 \r 删掉！二进制文件会损坏
        // 如果要读文本，加个独立的 ReadTextFile，或者只在后缀是 .json/.txt 时才处理
        // 现在直接留着原始字节

        if (outSize) *outSize = (uint32_t)m_fileBuffer.size();
        return m_fileBuffer.c_str();
    }

    bool Exists(const char* relPath) override {
        std::ifstream f(m_baseDir + relPath);
        return f.good();
    }

    const char* GetGameRoot() const override {
        return m_baseDir.c_str();
    }

private:
    std::string m_baseDir;
    std::string m_fileBuffer; // 保持指针有效的内部缓存
};

extern "C" RETRO_API IFileSystem* CreateFileSystem() { return new FileSystemImpl(); }
extern "C" RETRO_API void DestroyFileSystem(IFileSystem* p) { delete p; }