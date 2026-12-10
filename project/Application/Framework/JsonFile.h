#pragma once
#include "../../externals/nlohmann/json.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>

/// <summary>
/// path の JSON ファイルを開いて root に読み込む。開けない・JSON として読めないときは false を返し、root は変えない
/// </summary>
inline bool LoadJsonFile(const std::string &path, nlohmann::json &root) {
  std::ifstream file(path);
  if (!file.is_open()) {
    return false;
  }
  nlohmann::json loaded;
  try {
    file >> loaded;
  } catch (const nlohmann::json::exception &) {
    return false;
  }
  root = std::move(loaded);
  return true;
}

/// <summary>
/// root を path の JSON ファイルへ字下げ 4 で書き出す。入れるフォルダがなければ作る。書けなければ false
/// </summary>
inline bool SaveJsonFile(const std::string &path, const nlohmann::json &root) {
  const std::filesystem::path directory = std::filesystem::path(path).parent_path();
  if (!directory.empty() && !std::filesystem::exists(directory)) {
    std::filesystem::create_directories(directory);
  }
  std::ofstream file(path);
  if (!file.is_open()) {
    return false;
  }
  file << std::setw(4) << root << std::endl;
  return true;
}
