#pragma once

#include <deque>
#include <string>

extern std::deque<std::string> g_logLines;
void LogAdd(const char* s);