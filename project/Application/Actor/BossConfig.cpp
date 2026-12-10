#include "BossConfig.h"
#include "Framework/ConfigValue.h"

namespace {
// ボスの調整値のファイル
const char *const kConfigPath = "resources/config/BossConfig.json";
} // namespace

void BossConfig::Load() { LoadConfigFile(kConfigPath, *this); }

void BossConfig::Save() { SaveConfigFile(kConfigPath, *this); }

void BossConfig::DrawImGui() {
  DrawConfigImGui(kConfigPath, *this);
#ifdef USE_IMGUI
  ImGui::TextDisabled("Applied to the next boss that appears");
#endif
}
