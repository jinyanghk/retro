#pragma once

#include <string>
#include <vector>
#include <functional>
#include <unordered_map>

class Console {
public:
    static Console& Instance();

    void RegisterCommand(const std::string& name, const std::string& desc, std::function<void(const std::vector<std::string>&)> callback);
    void RegisterCVar(const std::string& name, const std::string& defaultValue, const std::string& desc);

    float GetFloat(const std::string& name, float def = 0.0f);
    int GetInt(const std::string& name, int def = 0);
    std::string GetString(const std::string& name, const std::string& def = "");
    void SetCVar(const std::string& name, const std::string& value);

    void Execute(const std::string& commandLine);
    void Log(const std::string& text);

    // ImGui 渲染
    void DrawImGui();
    
    bool IsVisible() const { return m_bVisible; }
    void ToggleVisible() { m_bVisible = !m_bVisible; }

private:
    Console() = default;

    struct CommandEntry {
        std::string desc;
        std::function<void(const std::vector<std::string>&)> callback;
    };

    struct CVarEntry {
        std::string desc;
        std::string value;
    };

    std::unordered_map<std::string, CommandEntry> m_Commands;
    std::unordered_map<std::string, CVarEntry> m_CVars;

    std::vector<std::string> m_Logs;
    char m_InputBuf[256] = "";
    bool m_bVisible = false;
    bool m_bScrollToBottom = false;

    std::vector<std::string> ParseArgs(const std::string& line);
};