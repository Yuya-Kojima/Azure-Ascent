#pragma once
#include "Framework/JsonFile.h"
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

// 調整値の構造体は、キーの名前と値を並べる Visit を持つ
//   template <class Visitor> void Visit(Visitor &&visit) { visit("maxHp", maxHp); ... }
// 読み込み・書き出し・ImGui はこの並びを 1 つずつたどって行う

/// <summary>
/// root[key] を value に読む（キーがない・型が違うときは value を変えない）
/// </summary>
inline void ReadConfigValue(const nlohmann::json &root, const std::string &key, float &value) {
  if (root.contains(key) && root[key].is_number()) {
    value = root[key].get<float>();
  }
}

inline void ReadConfigValue(const nlohmann::json &root, const std::string &key, int &value) {
  if (root.contains(key) && root[key].is_number()) {
    value = root[key].get<int>();
  }
}

inline void ReadConfigValue(const nlohmann::json &root, const std::string &key, bool &value) {
  if (root.contains(key) && root[key].is_boolean()) {
    value = root[key].get<bool>();
  }
}

/// <summary>
/// root[key] の数の配列を、先頭から count 個 values に読む（足りない・型が違うときはその要素を変えない）
/// </summary>
inline void ReadConfigArray(const nlohmann::json &root, const std::string &key, float *values, int count) {
  if (!root.contains(key) || !root[key].is_array()) {
    return;
  }
  const nlohmann::json &array = root[key];
  for (int i = 0; i < count && i < static_cast<int>(array.size()); ++i) {
    if (array[i].is_number()) {
      values[i] = array[i].get<float>();
    }
  }
}

template <class T, size_t N>
void ReadConfigValue(const nlohmann::json &root, const std::string &key, std::array<T, N> &values) {
  if (!root.contains(key) || !root[key].is_array()) {
    return;
  }
  const nlohmann::json &array = root[key];
  for (size_t i = 0; i < N && i < array.size(); ++i) {
    if (array[i].is_number()) {
      values[i] = array[i].get<T>();
    }
  }
}

inline void ReadConfigValue(const nlohmann::json &root, const std::string &key, Engine::Vector2 &value) {
  ReadConfigArray(root, key, &value.x, 2);
}

inline void ReadConfigValue(const nlohmann::json &root, const std::string &key, Engine::Vector3 &value) {
  ReadConfigArray(root, key, &value.x, 3);
}

inline void ReadConfigValue(const nlohmann::json &root, const std::string &key, Engine::Vector4 &value) {
  ReadConfigArray(root, key, &value.x, 4);
}

/// <summary>
/// value を root[key] に書く
/// </summary>
inline void WriteConfigValue(nlohmann::json &root, const std::string &key, float value) { root[key] = value; }
inline void WriteConfigValue(nlohmann::json &root, const std::string &key, int value) { root[key] = value; }
inline void WriteConfigValue(nlohmann::json &root, const std::string &key, bool value) { root[key] = value; }
template <class T, size_t N>
void WriteConfigValue(nlohmann::json &root, const std::string &key, const std::array<T, N> &values) {
  root[key] = values;
}
inline void WriteConfigValue(nlohmann::json &root, const std::string &key, Engine::Vector2 value) {
  root[key] = {value.x, value.y};
}
inline void WriteConfigValue(nlohmann::json &root, const std::string &key, const Engine::Vector3 &value) {
  root[key] = {value.x, value.y, value.z};
}
inline void WriteConfigValue(nlohmann::json &root, const std::string &key, const Engine::Vector4 &value) {
  root[key] = {value.x, value.y, value.z, value.w};
}

#ifdef USE_IMGUI
/// <summary>
/// ドラッグ 1 ピクセルで動かす量（今の値の 1%。0 に近い値は 0.001）
/// </summary>
inline float ConfigDragSpeed(float value) { return (std::max)(std::abs(value) * 0.01f, 0.001f); }

/// <summary>
/// key が色の値か（名前が Color / color で終わる）
/// </summary>
inline bool IsColorKey(const std::string &key) {
  constexpr size_t kSuffixLength = 5; // "Color" の文字数
  if (key.size() < kSuffixLength) {
    return false;
  }
  const std::string tail = key.substr(key.size() - kSuffixLength);
  return tail == "Color" || tail == "color";
}

// 色のパレットの設定（1 を超える明るさもそのまま扱う）
constexpr ImGuiColorEditFlags kConfigColorFlags = ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float;

/// <summary>
/// value を key の名前で ImGui に出す
/// </summary>
inline void DrawConfigValue(const std::string &key, float &value) {
  ImGui::DragFloat(key.c_str(), &value, ConfigDragSpeed(value));
}
inline void DrawConfigValue(const std::string &key, int &value) { ImGui::DragInt(key.c_str(), &value); }
inline void DrawConfigValue(const std::string &key, bool &value) { ImGui::Checkbox(key.c_str(), &value); }
inline void DrawConfigValue(const std::string &key, Engine::Vector2 &value) {
  ImGui::DragFloat2(key.c_str(), &value.x, ConfigDragSpeed((std::max)(std::abs(value.x), std::abs(value.y))));
}
inline void DrawConfigValue(const std::string &key, Engine::Vector3 &value) {
  if (IsColorKey(key)) {
    ImGui::ColorEdit3(key.c_str(), &value.x, kConfigColorFlags);
    return;
  }
  ImGui::DragFloat3(key.c_str(), &value.x,
                    ConfigDragSpeed((std::max)({std::abs(value.x), std::abs(value.y), std::abs(value.z)})));
}
inline void DrawConfigValue(const std::string &key, Engine::Vector4 &value) {
  if (IsColorKey(key)) {
    ImGui::ColorEdit4(key.c_str(), &value.x, kConfigColorFlags);
    return;
  }
  ImGui::DragFloat4(key.c_str(), &value.x, 0.01f);
}
template <size_t N> void DrawConfigValue(const std::string &key, std::array<int, N> &values) {
  ImGui::PushID(key.c_str());
  ImGui::TextUnformatted(key.c_str());
  for (size_t i = 0; i < N; ++i) {
    ImGui::PushID(static_cast<int>(i));
    ImGui::SetNextItemWidth(40.0f);
    ImGui::DragInt("##v", &values[i]);
    ImGui::PopID();
    if (i + 1 < N) {
      ImGui::SameLine();
    }
  }
  ImGui::PopID();
}
template <size_t N> void DrawConfigValue(const std::string &key, std::array<float, N> &values) {
  ImGui::PushID(key.c_str());
  ImGui::TextUnformatted(key.c_str());
  for (size_t i = 0; i < N; ++i) {
    ImGui::PushID(static_cast<int>(i));
    ImGui::SetNextItemWidth(60.0f);
    ImGui::DragFloat("##v", &values[i], ConfigDragSpeed(values[i]));
    ImGui::PopID();
    if (i + 1 < N) {
      ImGui::SameLine();
    }
  }
  ImGui::PopID();
}
#endif

/// <summary>
/// path の JSON を config に読む（ファイルにない値は今の値のまま）。読めなければ false
/// </summary>
template <class Config> bool LoadConfigFile(const std::string &path, Config &config) {
  nlohmann::json root;
  if (!LoadJsonFile(path, root)) {
    return false;
  }
  config.Visit([&root](const std::string &key, auto &value) { ReadConfigValue(root, key, value); });
  return true;
}

/// <summary>
/// config を path の JSON に書き出す。書けなければ false
/// </summary>
template <class Config> bool SaveConfigFile(const std::string &path, Config &config) {
  nlohmann::json root;
  config.Visit([&root](const std::string &key, const auto &value) { WriteConfigValue(root, key, value); });
  return SaveJsonFile(path, root);
}

/// <summary>
/// 保存・読み直しのボタンと、config の全部の値の ImGui
/// </summary>
template <class Config> void DrawConfigImGui(const std::string &path, Config &config) {
#ifdef USE_IMGUI
  ImGui::PushID(path.c_str());
  if (ImGui::Button("Save")) {
    SaveConfigFile(path, config);
  }
  ImGui::SameLine();
  if (ImGui::Button("Load")) {
    LoadConfigFile(path, config);
  }
  ImGui::SameLine();
  ImGui::TextDisabled("%s", path.c_str());
  config.Visit([](const std::string &key, auto &value) { DrawConfigValue(key, value); });
  ImGui::PopID();
#else
  (void)path;
  (void)config;
#endif
}
