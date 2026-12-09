#include "BossConfig.h"
#include "../../externals/nlohmann/json.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace {
const char *const kConfigDirectory = "resources/config";
const char *const kConfigPath = "resources/config/BossConfig.json";
} // namespace

void BossConfig::Load() {
  std::ifstream file(kConfigPath);
  if (!file.is_open()) {
    return;
  }
  nlohmann::json root;
  try {
    file >> root;
  } catch (const nlohmann::json::exception &) {
    return;
  }
  auto read = [&root](const char *key, auto &value) {
    if (root.contains(key) && root[key].is_number()) {
      value = root[key].get<std::remove_reference_t<decltype(value)>>();
    }
  };
  read("maxHp", maxHp);
  read("phase2HpRatio", phase2HpRatio);
  read("transitionSeconds", transitionSeconds);
  read("dashCooldownSeconds", dashCooldownSeconds);
  read("dashCooldownTurns", dashCooldownTurns);
  read("bitHp", bitHp);
}

void BossConfig::Save() const {
  nlohmann::json root;
  root["maxHp"] = maxHp;
  root["phase2HpRatio"] = phase2HpRatio;
  root["transitionSeconds"] = transitionSeconds;
  root["dashCooldownSeconds"] = dashCooldownSeconds;
  root["dashCooldownTurns"] = dashCooldownTurns;
  root["bitHp"] = bitHp;
  if (!std::filesystem::exists(kConfigDirectory)) {
    std::filesystem::create_directories(kConfigDirectory);
  }
  std::ofstream file(kConfigPath);
  if (file.is_open()) {
    file << std::setw(4) << root << std::endl;
  }
}

void BossConfig::DrawImGui() {
#ifdef USE_IMGUI
  if (ImGui::Button("Save Boss Config")) {
    Save();
  }
  ImGui::SameLine();
  if (ImGui::Button("Load Boss Config")) {
    Load();
  }
  ImGui::DragInt("Max HP", &maxHp, 10.0f, 1, 100000);
  ImGui::SliderFloat("Phase2 HP Ratio", &phase2HpRatio, 0.0f, 1.0f);
  ImGui::DragFloat("Transition Seconds", &transitionSeconds, 0.1f, 0.1f, 30.0f);
  ImGui::DragFloat("Dash Cooldown Seconds", &dashCooldownSeconds, 0.1f, 0.0f, 30.0f);
  ImGui::DragInt("Dash Cooldown Turns", &dashCooldownTurns, 1.0f, 0, 20);
  ImGui::DragInt("Bit HP", &bitHp, 1.0f, 1, 10000);
  ImGui::TextDisabled("HP is applied to the next boss that appears");
#endif
}
