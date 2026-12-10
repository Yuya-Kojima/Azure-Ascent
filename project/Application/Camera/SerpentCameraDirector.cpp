#include "Camera/SerpentCameraDirector.h"
#include "Framework/JsonFile.h"
#include "Camera/RailCamera.h"
#include "../../externals/nlohmann/json.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace {
const char *const kConfigDirectory = "resources/config";
const char *const kConfigPath = "resources/config/SerpentCameraConfig.json";

// 出来事 1 つぶんの揺れ
struct EventShake {
  MechSerpent::Event event; // 揺らす出来事
  float intensity;          // 揺れの強さ
  float seconds;            // 揺れる秒数
};
} // namespace

void SerpentCameraDirector::Initialize() { LoadConfig(); }

void SerpentCameraDirector::OnEvent(MechSerpent::Event event, const MechSerpent &serpent,
                                    RailCamera &railCamera) {
  // 出来事ごとの揺れの表（表にない出来事では揺らさない）
  const std::array<EventShake, 3> eventShakes = {{
      {MechSerpent::Event::SegmentExploded, segmentShakeIntensity_, segmentShakeSeconds_}, // 体の節 1 個の爆発
      {MechSerpent::Event::HeadExploded, headShakeIntensity_, headShakeSeconds_},          // 頭の爆発
      {MechSerpent::Event::WallRumbled, wallShakeIntensity_, wallShakeSeconds_},           // 前触れで壁が揺れた
  }};
  // 表にある出来事なら、その強さと秒数で揺らす
  const auto shake = std::find_if(eventShakes.begin(), eventShakes.end(),
                                  [event](const EventShake &s) { return s.event == event; });
  if (shake != eventShakes.end()) {
    railCamera.Shake(shake->intensity, shake->seconds);
  }

  // 出番の始まり・溜め・終わりでは、画角・レールの速さ・顔の向きを動かす
  switch (event) {
  case MechSerpent::Event::Appeared:
    // 最後の見せ場なら、終わるまで顔の向きのキーを止める
    if (serpent.IsFinal()) {
      railCamera.HoldLook(climaxLookHoldT_);
    }
    break;
  case MechSerpent::Event::ChargeStarted:
    // 光り始めた合図に、光る節の真ん中を中心に拡大して、保って、戻す。最後の見せ場ならレールも遅くする
    railCamera.PunchZoom(serpent.GetCoreCenter(), serpent.IsPreview() ? previewPunchFovScale_ : punchFovScale_,
                         punchInSeconds_, punchHoldSeconds_, punchOutSeconds_);
    if (serpent.IsFinal()) {
      railCamera.ChangeEventSpeedScale(climaxSpeedScale_, climaxSlowSeconds_);
    }
    break;
  case MechSerpent::Event::Ended:
    if (serpent.IsFinal()) {
      railCamera.ChangeEventSpeedScale(1.0f, climaxRestoreSeconds_);
      railCamera.ReleaseLook(climaxLookReleaseSeconds_);
    }
    break;
  default:
    break;
  }
}

void SerpentCameraDirector::VisitConfigValues(
    const std::function<void(const std::string &key, float &value)> &visit) {
  visit("punchFovScale", punchFovScale_);
  visit("previewPunchFovScale", previewPunchFovScale_);
  visit("punchInSeconds", punchInSeconds_);
  visit("punchHoldSeconds", punchHoldSeconds_);
  visit("punchOutSeconds", punchOutSeconds_);
  visit("climaxSpeedScale", climaxSpeedScale_);
  visit("climaxSlowSeconds", climaxSlowSeconds_);
  visit("climaxRestoreSeconds", climaxRestoreSeconds_);
  visit("climaxLookHoldT", climaxLookHoldT_);
  visit("climaxLookReleaseSeconds", climaxLookReleaseSeconds_);
  visit("segmentShakeIntensity", segmentShakeIntensity_);
  visit("segmentShakeSeconds", segmentShakeSeconds_);
  visit("headShakeIntensity", headShakeIntensity_);
  visit("headShakeSeconds", headShakeSeconds_);
  visit("wallShakeIntensity", wallShakeIntensity_);
  visit("wallShakeSeconds", wallShakeSeconds_);
}

#ifdef USE_IMGUI
void SerpentCameraDirector::DrawImGui() {
  ImGui::SeparatorText("大蛇のカメラ");
  ImGui::PushID("SerpentCamera");
  ImGui::TextDisabled("光り始めの合図（画角を狭めて、保って、戻す）");
  ImGui::DragFloat("画角の倍率", &punchFovScale_, 0.01f, 0.2f, 1.0f, "%.2f");
  ImGui::DragFloat("画角の倍率（予告）", &previewPunchFovScale_, 0.01f, 0.2f, 1.0f, "%.2f");
  ImGui::DragFloat("押し込む秒", &punchInSeconds_, 0.01f, 0.0f, 2.0f, "%.2f");
  ImGui::DragFloat("保つ秒", &punchHoldSeconds_, 0.01f, 0.0f, 2.0f, "%.2f");
  ImGui::DragFloat("戻す秒", &punchOutSeconds_, 0.01f, 0.0f, 2.0f, "%.2f");
  ImGui::TextDisabled("最後の見せ場の間");
  ImGui::DragFloat("レールの速さの倍率", &climaxSpeedScale_, 0.01f, 0.0f, 1.0f, "%.2f");
  ImGui::DragFloat("遅くする秒", &climaxSlowSeconds_, 0.01f, 0.0f, 5.0f, "%.2f");
  ImGui::DragFloat("速さを戻す秒", &climaxRestoreSeconds_, 0.01f, 0.0f, 5.0f, "%.2f");
  ImGui::DragFloat("顔の向きを止める t", &climaxLookHoldT_, 0.01f, 0.0f, 0.0f, "%.2f");
  ImGui::DragFloat("顔の向きを戻す秒", &climaxLookReleaseSeconds_, 0.01f, 0.0f, 10.0f, "%.2f");
  ImGui::TextDisabled("出来事ごとの揺れ（強さ・秒数）");
  ImGui::DragFloat2("体の節の爆発", &segmentShakeIntensity_, 0.01f, 0.0f, 5.0f, "%.2f");
  ImGui::DragFloat2("頭の爆発", &headShakeIntensity_, 0.01f, 0.0f, 5.0f, "%.2f");
  ImGui::DragFloat2("前触れの壁の揺れ", &wallShakeIntensity_, 0.01f, 0.0f, 5.0f, "%.2f");
  if (ImGui::Button("大蛇のカメラを保存")) {
    SaveConfig();
  }
  ImGui::SameLine();
  if (ImGui::Button("読み直す")) {
    LoadConfig();
  }
  ImGui::PopID();
  ImGui::Spacing();
}
#endif

void SerpentCameraDirector::LoadConfig() {
  nlohmann::json root;
  if (!LoadJsonFile(kConfigPath, root)) {
    return;
  }
  // ファイルにないキーは今の値のまま
  VisitConfigValues([&](const std::string &key, float &value) {
    if (root.contains(key) && root[key].is_number()) {
      value = root[key].get<float>();
    }
  });
}

void SerpentCameraDirector::SaveConfig() {
  nlohmann::json root;
  VisitConfigValues([&](const std::string &key, float &value) { root[key] = value; });
  SaveJsonFile(kConfigPath, root);
}
