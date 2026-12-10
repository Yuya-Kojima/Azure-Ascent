#include "UiPlate.h"
#include "Core/WindowSystem.h"
#include "Framework/ConfigValue.h"
#include "Math/MathUtil.h"
#include "Sprite/Sprite.h"

namespace {
const Engine::Transform kUvTransform = {
    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
const float kScreenWidth = Engine::WindowSystem::kClientWidthF; // 画面の幅（px）。板の右端

/// <summary>
/// UI の後ろの板の調整値（resources/config/UiPlateConfig.json）
/// </summary>
struct UiPlateConfig {
  float edgeWidth = 1.0f; // 縁の線の太さ（px）
  float plateAlpha = 0.9f; // 板の不透明度
  float edgeAlpha = 0.6f; // 縁の線の不透明度

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("edgeWidth", edgeWidth);
    visit("plateAlpha", plateAlpha);
    visit("edgeAlpha", edgeAlpha);
  }
};

// UI の後ろの板の調整値のファイル
const char *const kConfigPath = "resources/config/UiPlateConfig.json";
// UI の後ろの板の調整値
UiPlateConfig config;
} // namespace

void UiPlate::LoadConfig() { LoadConfigFile(kConfigPath, config); }

void UiPlate::DrawConfigImGui() { ::DrawConfigImGui(kConfigPath, config); }

UiPlate::UiPlate() = default;

UiPlate::~UiPlate() = default;

void UiPlate::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  auto create = [spriteRenderer]() {
    auto sprite = std::make_unique<Engine::Sprite>();
    sprite->Initialize(spriteRenderer, "resources/white1x1.png");
    sprite->SetAnchorPoint({0.0f, 0.0f});
    return sprite;
  };
  plate_ = create();
  for (auto &edge : edges_) {
    edge = create();
  }
}

void UiPlate::Set(float left, float top, float bottom, float alpha) {
  auto place = [](Engine::Sprite &sprite, Engine::Vector2 pos, Engine::Vector2 size,
                  const float color[3], float a) {
    sprite.SetPosition(pos);
    sprite.SetSize(size);
    sprite.SetColor({color[0], color[1], color[2], a});
    sprite.Update(kUvTransform);
  };
  const float width = kScreenWidth - left;
  const float height = bottom - top;
  const float edgeAlpha = config.edgeAlpha * alpha;
  place(*plate_, {left, top}, {width, height}, UiColor::kPlate,
        config.plateAlpha * alpha);
  place(*edges_[0], {left, top}, {width, config.edgeWidth}, UiColor::kGold,
        edgeAlpha);
  place(*edges_[1], {left, top}, {config.edgeWidth, height}, UiColor::kGold,
        edgeAlpha);
  place(*edges_[2], {left, bottom - config.edgeWidth}, {width, config.edgeWidth},
        UiColor::kGold, edgeAlpha);
}

void UiPlate::Draw() {
  plate_->Draw();
  for (auto &edge : edges_) {
    edge->Draw();
  }
}
