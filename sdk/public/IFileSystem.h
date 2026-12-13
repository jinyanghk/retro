#pragma once
#include <cstdint>

class IFileSystem {
public:
    virtual ~IFileSystem() = default;

    virtual bool Init(const char* gameRoot) = 0;
    virtual void Shutdown() = 0;

    // 读整个文件到内部缓冲，返回指针，长度写入 outSize
    // 调用方不释放，生命周期到下一次 ReadFile 或 Shutdown
    virtual const char* ReadFile(const char* relPath, uint32_t* outSize) = 0;

    virtual bool Exists(const char* relPath) = 0;

    virtual const char* GetGameRoot() const = 0;
};