#pragma once

class IConsole {
public:
    virtual ~IConsole() = default;

    virtual void Print(const char* line) = 0;
    virtual void Error(const char* line) = 0;

    // 命令回调：args 是 null 结尾的字符串数组，argCount 是数量
    using CommandFn = void (*)(const char** args, int argCount, void* userData);
    virtual void RegisterCommand(const char* name, CommandFn fn, void* userData) = 0;
};