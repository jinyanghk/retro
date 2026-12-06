#include "Console.h"
#include "imgui.h"
#include <sstream>
#include <algorithm>
#include <cstdio>

Console& Console::Instance() {
    static Console instance;
    return instance;
}

void Console::RegisterCommand(const std::string& name, const std::string& desc, std::function<void(const std::vector<std::string>&)> callback) {
    m_Commands[name] = { desc, callback };
}

void Console::RegisterCVar(const std::string& name, const std::string& defaultValue, const std::string& desc) {
    m_CVars[name] = { desc, defaultValue };
}

float Console::GetFloat(const std::string& name, float def) {
    auto it = m_CVars.find(name);
    if (it != m_CVars.end()) return std::stof(it->second.value);
    return def;
}

int Console::GetInt(const std::string& name, int def) {
    auto it = m_CVars.find(name);
    if (it != m_CVars.end()) return std::stoi(it->second.value);
    return def;
}

std::string Console::GetString(const std::string& name, const std::string& def) {
    auto it = m_CVars.find(name);
    if (it != m_CVars.end()) return it->second.value;
    return def;
}

void Console::SetCVar(const std::string& name, const std::string& value) {
    auto it = m_CVars.find(name);
    if (it != m_CVars.end()) it->second.value = value;
}

void Console::Log(const std::string& text) {
    m_Logs.push_back(text);
    m_bScrollToBottom = true;
}

std::vector<std::string> Console::ParseArgs(const std::string& line) {
    std::vector<std::string> args;
    std::string current;
    for (char c : line) {
        if (c == ' ' || c == '\t') {
            if (!current.empty()) {
                args.push_back(current);
                current.clear();
            }
        } else {
            current += c;
        }
    }
    if (!current.empty()) args.push_back(current);
    return args;
}

void Console::Execute(const std::string& commandLine) {
    if (commandLine.empty()) return;

    auto args = ParseArgs(commandLine);
    if (args.empty()) return;

    std::string cmd = args[0];
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), ::tolower);

    // 1. 尝试执行命令
    auto cmdIt = m_Commands.find(cmd);
    if (cmdIt != m_Commands.end()) {
        std::vector<std::string> cmdArgs(args.begin() + 1, args.end());
        cmdIt->second.callback(cmdArgs);
        return;
    }

    // 2. 尝试修改变量
    auto cvarIt = m_CVars.find(cmd);
    if (cvarIt != m_CVars.end()) {
        if (args.size() > 1) {
            cvarIt->second.value = args[1];
            Log(cmd + " = " + args[1]);
        } else {
            Log(cmd + " = " + cvarIt->second.value);
        }
        return;
    }

    Log("[ERR] Unknown command or cvar: " + cmd);
}

void Console::DrawImGui() {
    if (!m_bVisible) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.8f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.1f, 0), ImGuiCond_FirstUseEver);

    ImGui::Begin("Console", &m_bVisible, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

    // 日志输出区
    float footer_height_to_reserve = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing();
    ImGui::BeginChild("ScrollingRegion", ImVec2(0, -footer_height_to_reserve), false, ImGuiWindowFlags_HorizontalScrollbar);
    for (const auto& log : m_Logs) {
        ImGui::TextUnformatted(log.c_str());
    }
    if (m_bScrollToBottom) {
        ImGui::SetScrollHereY(1.0f);
        m_bScrollToBottom = false;
    }
    ImGui::EndChild();

    ImGui::Separator();

    // 输入区
    bool reclaim_focus = false;
    ImGui::PushItemWidth(-1);
    if (ImGui::InputText("##Input", m_InputBuf, sizeof(m_InputBuf), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory)) {
        std::string line(m_InputBuf);
        if (!line.empty()) {
            Log("> " + line);
            Execute(line);
            m_InputBuf[0] = '\0';
        }
        reclaim_focus = true;
    }
    ImGui::PopItemWidth();

    ImGui::SetItemDefaultFocus();
    if (reclaim_focus) ImGui::SetKeyboardFocusHere(-1);

    ImGui::End();
}