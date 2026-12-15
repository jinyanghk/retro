#include "IConsole.h"
#include "RetroAPI.h"
#include <iostream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <string>

class ConsoleImpl : public IConsole {
public:
    void Print(const char* line) override {
        m_logs.push_back(line);
        if (m_logs.size() > 100) m_logs.erase(m_logs.begin());
        std::cout << line << std::endl; 
    }

    void Error(const char* line) override {
        Print((std::string("[ERROR] ") + line).c_str());
    }

    void RegisterCommand(const char* name, CommandFn fn, void* userData) override {
        m_commands[name] = { fn, userData };
    }

    void ToggleVisible() override { m_visible = !m_visible; }
    bool IsVisible() const override { return m_visible; }

    void AddInputChar(char c) override { m_inputBuffer += c; }
    void BackspaceInput() override { if (!m_inputBuffer.empty()) m_inputBuffer.pop_back(); }
    
    void SubmitInput() override {
        if (m_inputBuffer.empty()) return;
        
        // 修复 1：用 std::string 拼接
        Print((std::string("> ") + m_inputBuffer).c_str());
        
        std::istringstream iss(m_inputBuffer);
        std::string cmd;
        iss >> cmd;
        
        std::vector<std::string> args;
        std::string arg;
        while (iss >> arg) args.push_back(arg);
        
        auto it = m_commands.find(cmd);
        if (it != m_commands.end()) {
            std::vector<const char*> cArgs;
            for (auto& a : args) cArgs.push_back(a.c_str());
            it->second.fn(cArgs.data(), (int)cArgs.size(), it->second.userData);
        } else {
            // 修复 2：这里同理
            Print((std::string("Unknown command: ") + cmd).c_str());
        }
        m_inputBuffer.clear();
    }

    ConsoleSnapshot GetSnapshot() const override {
        return { m_visible, m_inputBuffer.c_str(), &m_logs };
    }

    int GetLogCount() const override { return (int)m_logs.size(); }
    const char* GetLogLine(int index) const override {
        if (index < 0 || index >= (int)m_logs.size()) return "";
        return m_logs[index].c_str();
    }

    const char* GetInputBuffer() const override { return m_inputBuffer.c_str(); }

private:
    struct Command { CommandFn fn; void* userData; };
    std::unordered_map<std::string, Command> m_commands;
    std::vector<std::string> m_logs;
    std::string m_inputBuffer;
    bool m_visible = false;
};

extern "C" RETRO_API IConsole* CreateConsole() { return new ConsoleImpl(); }
extern "C" RETRO_API void DestroyConsole(IConsole* p) { delete p; }