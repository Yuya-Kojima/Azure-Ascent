#pragma once
#include <string>

namespace Engine {

namespace Logger {

void Log(const std::string &message);

// Editor Console UI用のログ取得・クリア関数
std::string GetConsoleLog();
void ClearConsoleLog();

};

} // namespace Engine
