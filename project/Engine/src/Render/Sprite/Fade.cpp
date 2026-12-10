#include "Sprite/Fade.h"
#include "Debug/Logger.h"
#include "Renderer/SpriteRenderer.h"
#include "Sprite/Sprite.h"

#include <algorithm>
#include <array>
#include <cassert>

namespace Engine {

namespace {
// 板 1 枚で画面を覆う遷移 1 種類ぶんの置き方
struct PlateLayout {
  Engine::Vector2 anchor;   // 板のアンカー。画面の同じ割合の位置に置く
  bool growsWidth;  // 進行度に合わせて幅を伸ばすか
  bool growsHeight; // 進行度に合わせて高さを伸ばすか
  bool fadesAlpha;  // 進行度をそのまま不透明度にするか（しないときは不透明）
};

// 板で覆う遷移の表。Fade::FadeType の Solid〜WipeDown の並びと同じ
constexpr std::array<PlateLayout, 5> kPlateLayouts = {{
    {{0.0f, 0.0f}, false, false, true}, // Solid：全画面で不透明度を上げる
    {{0.0f, 0.0f}, true, false, false}, // WipeLeft：左端を固定して右へ伸ばす
    {{1.0f, 0.0f}, true, false, false}, // WipeRight：右端を固定して左へ伸ばす
    {{0.0f, 1.0f}, false, true, false}, // WipeUp：下端を固定して上へ伸ばす
    {{0.0f, 0.0f}, false, true, false}, // WipeDown：上端を固定して下へ伸ばす
}};

// 緩急なし（t をそのまま返す）
float EaseLinear(float t) { return t; }

// 緩急の種類ごとの関数の表。Fade::EasingType の並びと同じ
constexpr float kMinDurationSec = 0.0001f; // 割り算に使う長さの下限（秒）
constexpr std::array<float (*)(float), 4> kEasingFunctions = {
    EaseLinear,             // Linear
    Engine::EaseOutCubic,   // EaseOutCubic
    Engine::EaseInOutCubic, // EaseInOutCubic
    Engine::EaseOutQuint,   // EaseOutQuint
};
} // namespace

void Fade::Initialize(SpriteRenderer *spriteRenderer,
                      const std::string &texturePath) {

  spriteRenderer_ = spriteRenderer;
  texturePath_ = texturePath;

  assert(spriteRenderer_ && "Fade::Initialize: spriteRenderer is null");

  sprite_ = std::make_unique<Sprite>();

  sprite_->Initialize(spriteRenderer_, texturePath_);

  sprite_->SetAnchorPoint({0.0f, 0.0f});
  sprite_->SetPosition({0.0f, 0.0f});
  sprite_->SetSize(
      {float(Engine::WindowSystem::kClientWidth), float(Engine::WindowSystem::kClientHeight)});

  // 雲遷移用の全画面スプライト。雲の形・流れはすべてシェーダー側で作る
  cloudSprite_ = std::make_unique<Sprite>();
  cloudSprite_->Initialize(spriteRenderer_, kCloudTexturePath_);
  cloudSprite_->SetAnchorPoint({0.0f, 0.0f});
  cloudSprite_->SetPosition({0.0f, 0.0f});
  cloudSprite_->SetSize(
      {float(Engine::WindowSystem::kClientWidth), float(Engine::WindowSystem::kClientHeight)});
  cloudSprite_->SetUIEffectParams(0.0f, kCloudEffectType_);

  state_ = State::Idle;
  alpha_ = 1.0f;
  target_ = 1.0f;
  speed_ = 0.0f;

  // 黒で初期化
  color_ = Engine::Vector4{0.0f, 0.0f, 0.0f, 1.0f};

  ApplyToSprite_();
}

void Fade::Finalize() {
  cloudSprite_.reset();
  sprite_.reset();
  spriteRenderer_ = nullptr;
  texturePath_.clear();
  state_ = State::Idle;
  alpha_ = 0.0f;
  target_ = 0.0f;
  speed_ = 1.0f;
  color_ = Engine::Vector4{0.0f, 0.0f, 0.0f, 1.0f};
}

void Fade::StartFadeOut(float durationSec) {
  StartFadeOut(durationSec, type_, Engine::Vector4{0, 0, 0, 1},
               EasingType::EaseOutCubic);
}

void Fade::StartFadeIn(float durationSec) {
  StartFadeIn(durationSec, type_, Engine::Vector4{0, 0, 0, 1},
              EasingType::EaseOutCubic);
}

void Fade::StartFadeOut(float durationSec, FadeType type, const Engine::Vector4 &color,
                        EasingType easing) {
  if (!sprite_)
    return;

  type_ = type;
  color_ = color;
  easing_ = easing;

  durationSec = (std::max)(durationSec, kMinDurationSec);
  state_ = State::FadingOut;
  target_ = 1.0f;
  speed_ = 1.0f / durationSec;

  ApplyToSprite_();
}

void Fade::StartFadeIn(float durationSec, FadeType type, const Engine::Vector4 &color,
                       EasingType easing) {
  if (!sprite_)
    return;

  type_ = type;
  color_ = color;
  easing_ = easing;

  durationSec = (std::max)(durationSec, kMinDurationSec);
  state_ = State::FadingIn;
  target_ = 0.0f;
  speed_ = 1.0f / durationSec;

  if (alpha_ <= 0.0f) {
    alpha_ = 1.0f;
  }

  ApplyToSprite_();
}

void Fade::Update(float deltaTime) {
  if (!sprite_) {
    return;
  }

  Engine::Transform uv{};
  uv.scale = {1.0f, 1.0f, 1.0f};
  uv.rotate = {0.0f, 0.0f, 0.0f};
  uv.translate = {0.0f, 0.0f, 0.0f};
  sprite_->Update(uv);
  cloudSprite_->Update(uv);

  // 雲が見えている間は時間を進めて流し続ける（覆いきって待機している間も含む）
  if (IsCloudType_() && alpha_ > 0.0f) {
    cloudTime_ += deltaTime;
    cloudSprite_->SetUIEffectParams(cloudTime_, kCloudEffectType_);
  }

  if (state_ == State::Idle) {
    return;
  }

  // 方向に応じて alpha を動かす
  if (state_ == State::FadingOut) {
    alpha_ += speed_ * deltaTime;
    if (alpha_ >= target_) {
      alpha_ = target_;
      state_ = State::Idle;
    }
  } else if (state_ == State::FadingIn) {
    alpha_ -= speed_ * deltaTime;
    if (alpha_ <= target_) {
      alpha_ = target_;
      state_ = State::Idle;
    }
  }

  alpha_ = std::clamp(alpha_, 0.0f, 1.0f);
  ApplyToSprite_();
}

void Fade::Draw() {
  if (!sprite_) {
    return;
  }

  if (alpha_ <= 0.0f) {
    return;
  }

  if (IsCloudType_()) {
    // 雲は UIEffect のパイプラインで描き、後続の 2D 描画のために通常設定へ戻す
    spriteRenderer_->BeginUIEffect();
    cloudSprite_->DrawUIEffect();
    spriteRenderer_->Begin();
    return;
  }

  sprite_->Draw();
}

Fade::Fade() = default;

Fade::~Fade() = default;

void Fade::ApplyPlate_(float eased) {
  const PlateLayout &layout = kPlateLayouts[static_cast<size_t>(type_)];
  const float screenWidth = float(Engine::WindowSystem::kClientWidth);
  const float screenHeight = float(Engine::WindowSystem::kClientHeight);

  Engine::Vector4 c = color_;
  c.w = layout.fadesAlpha ? eased : 1.0f;
  sprite_->SetColor(c);

  // アンカーの点を画面の同じ割合の位置に置き、伸ばす辺だけ進行度を掛ける
  sprite_->SetAnchorPoint(layout.anchor);
  sprite_->SetPosition({screenWidth * layout.anchor.x, screenHeight * layout.anchor.y});
  sprite_->SetSize({layout.growsWidth ? screenWidth * eased : screenWidth,
                    layout.growsHeight ? screenHeight * eased : screenHeight});
}

void Fade::ApplyCloud_(float eased) {
  // 雲の色（color_ の rgb）。透明度はシェーダー側で進行度と雲の濃さから決める
  Engine::Vector4 c = color_;
  c.w = 1.0f;
  cloudSprite_->SetColor(c);
  cloudSprite_->SetCloudShadeColors(cloudShadowColor_, cloudGlowColor_);

  // 晴れるときは縦の向きを反転して、覆うときと同じく上から晴らす
  const bool isClearing = (state_ == State::FadingIn);
  const float glowStrength =
      isClearing ? cloudGlowClearing_ : cloudGlowCovering_;

  // 降下は覆う・晴れるの向きと雲の流れる向きを上下逆にする
  const bool isDescend = (type_ == FadeType::CloudDescend);

  // 進行度をそのまましきい値として渡す
  cloudSprite_->SetDissolveParams(eased, cloudEdgeWidth_, isClearing,
                                  glowStrength, isDescend);
}

bool Fade::IsCloudType_() const {
  return type_ == FadeType::Cloud || type_ == FadeType::CloudDescend;
}

void Fade::ApplyToSprite_() {
  if (!sprite_) {
    return;
  }

  float t = std::clamp(alpha_, 0.0f, 1.0f);
  float eased = ApplyEasing_(t, easing_);

  ApplyByType_(eased);
}

float Fade::ApplyEasing_(float t, EasingType easing) {
  t = std::clamp(t, 0.0f, 1.0f);
  return kEasingFunctions[static_cast<size_t>(easing)](t);
}

void Fade::ApplyByType_(float eased) {
  if (IsCloudType_()) {
    ApplyCloud_(eased);
  } else {
    ApplyPlate_(eased);
  }
}

} // namespace Engine