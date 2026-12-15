// sdk/public/IConsole.h
#pragma once
#include <string>
#include <vector>

// 提供给 librenderer 画 UI 用的只读快照
struct ConsoleSnapshot {
    bool isVisible = false;
    const char* inputBuffer = nullptr;
    const std::vector<std::string>* logs = nullptr;
};

class IConsole {
public:
    virtual ~IConsole() = default;

    virtual void Print(const char* line) = 0;
    virtual void Error(const char* line) = 0;

    using CommandFn = void (*)(const char** args, int argCount, void* userData);
    virtual void RegisterCommand(const char* name, CommandFn fn, void* userData) = 0;

    // 控制台开关逻辑（由 launcher 或 hl2game 触发）
    virtual void ToggleVisible() = 0;
    virtual bool IsVisible() const = 0;

    // 输入处理（launcher 截获 SDL 文本输入时调用）
    virtual void AddInputChar(char c) = 0;
    virtual void BackspaceInput() = 0;
    virtual void SubmitInput() = 0;

    // 👇 给 librenderer 每帧拉取数据用
    virtual ConsoleSnapshot GetSnapshot() const = 0;

    virtual int GetLogCount() const = 0;
    virtual const char* GetLogLine(int index) const = 0;

    virtual const char* GetInputBuffer() const = 0;
};