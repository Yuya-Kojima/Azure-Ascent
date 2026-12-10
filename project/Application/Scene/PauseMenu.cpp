#include "PauseMenu.h"
#include "Core/GameTime.h"
#include "Core/WindowSystem.h"
#include "Audio/SoundManager.h"
#include "Framework/ConfigValue.h"
#include "Framework/MenuInput.h"
#include "Input/Input.h"
#include "Math/MathUtil.h"
#include "Sprite/Sprite.h"
#include "UiText.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
const Engine::Transform kUvTransform = {
    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
const float kFrameSec = Engine::kFixedDeltaTime;
const std::string kDir = "resources/UI/Pause/";
// 文字の画像の縁の余白（px）。make_intro_text.py の縁のぼかし半径 × 3
const float kTextPad = 12.0f;
const float kChoicePad = 15.0f;

//---- 配置（1280x720 の px）----
const float kScreenWidth = Engine::WindowSystem::kClientWidthF;
const float kScreenHeight = Engine::WindowSystem::kClientHeightF;

/// <summary>
/// ポーズの画面の調整値（resources/config/PauseMenuConfig.json）
/// </summary>
struct PauseMenuConfig {
  float dimAlpha = 0.35f; // 画面を暗くする黒の不透明度
  float plateLeft = 900.0f;
  float plateTop = 200.0f;
  float plateBottom = 500.0f;
  float contentLeft = 944.0f; // 板の左端 + 中の余白 44
  float contentRight = 1236.0f; // 画面の右端 - 中の余白 44
  float plateSlide = 40.0f; // 板が現れるときに右からずれてくる量
  // 1. 「一時停止」と線
  float titleY = 248.0f;
  float titleLineY = 276.0f;
  float lineHeight = 1.0f;
  float lineAlpha = 0.6f;
  // 2. 3 つの選択肢（縦）
  float itemTop = 330.0f;
  float itemStep = 56.0f;
  // 3. 確認
  float warnY = 322.0f;
  float askY = 362.0f;
  float confirmChoiceY = 442.0f;
  float confirmChoiceGap = 56.0f; // 「はい」と「いいえ」の間
  // 選択肢の共通
  float underlineOffset = 22.0f; // 選択肢の縦の中心から下線まで
  float underlineHeight = 2.0f;
  float unfocusedAlpha = 0.6f;

  //---- 時間（秒）----
  float openSec = 0.2f; // 板が現れきるまで
  float pageFadeSec = 0.12f; // 板の中身が変わってから現れきるまで
  float focusMoveSec = 0.12f; // 下線が隣の選択肢へ移りきるまで

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("dimAlpha", dimAlpha);
    visit("plateLeft", plateLeft);
    visit("plateTop", plateTop);
    visit("plateBottom", plateBottom);
    visit("contentLeft", contentLeft);
    visit("contentRight", contentRight);
    visit("plateSlide", plateSlide);
    visit("titleY", titleY);
    visit("titleLineY", titleLineY);
    visit("lineHeight", lineHeight);
    visit("lineAlpha", lineAlpha);
    visit("itemTop", itemTop);
    visit("itemStep", itemStep);
    visit("warnY", warnY);
    visit("askY", askY);
    visit("confirmChoiceY", confirmChoiceY);
    visit("confirmChoiceGap", confirmChoiceGap);
    visit("underlineOffset", underlineOffset);
    visit("underlineHeight", underlineHeight);
    visit("unfocusedAlpha", unfocusedAlpha);
    visit("openSec", openSec);
    visit("pageFadeSec", pageFadeSec);
    visit("focusMoveSec", focusMoveSec);
  }
};

// ポーズの画面の調整値のファイル
const char *const kConfigPath = "resources/config/PauseMenuConfig.json";
// ポーズの画面の調整値
PauseMenuConfig config;

/// <summary>
/// 下線の位置 pos を target へ、1 フレーム分だけ近づける（1 つ隣まで config.focusMoveSec）
/// </summary>
float MoveFocus(float pos, float target) {
  const float step = kFrameSec / config.focusMoveSec;
  return pos + std::clamp(target - pos, -step, step);
}

/// <summary>
/// 下線が index の選択肢にどれだけ乗っているか（0〜1）
/// </summary>
float FocusWeight(float focusPos, int index) {
  return std::clamp(1.0f - std::abs(focusPos - static_cast<float>(index)), 0.0f, 1.0f);
}
} // namespace

void PauseMenu::LoadConfig() { LoadConfigFile(kConfigPath, config); }

void PauseMenu::DrawConfigImGui() { ::DrawConfigImGui(kConfigPath, config); }

PauseMenu::PauseMenu() = default;

PauseMenu::~PauseMenu() = default;

void PauseMenu::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  const Engine::Vector2 kLeftTop = {0.0f, 0.0f};
  const Engine::Vector2 kLeftCenter = {0.0f, 0.5f};

  dim_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftTop);
  plate_.Initialize(spriteRenderer);
  title_ = Engine::Sprite::Create(spriteRenderer, kDir + "pause_title.png", kLeftCenter);
  titleLine_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);
  items_[kResumeIndex] = Engine::Sprite::Create(spriteRenderer, kDir + "pause_resume.png", kLeftCenter);
  items_[kAgainIndex] = Engine::Sprite::Create(spriteRenderer, "resources/UI/Score/choice_again.png", kLeftCenter);
  items_[kBaseIndex] = Engine::Sprite::Create(spriteRenderer, "resources/UI/Score/choice_base.png", kLeftCenter);
  warn_ = Engine::Sprite::Create(spriteRenderer, kDir + "pause_warn.png", kLeftCenter);
  askAgain_ = Engine::Sprite::Create(spriteRenderer, kDir + "pause_ask_again.png", kLeftCenter);
  askBase_ = Engine::Sprite::Create(spriteRenderer, kDir + "pause_ask_base.png", kLeftCenter);
  yes_ = Engine::Sprite::Create(spriteRenderer, kDir + "pause_yes.png", kLeftCenter);
  no_ = Engine::Sprite::Create(spriteRenderer, kDir + "pause_no.png", kLeftCenter);
  underline_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);
}

void PauseMenu::Open() {
  isOpen_ = true;
  timer_ = 0.0f;
  pendingChoice_ = Choice::None;
  hasChosen_ = false;
  focused_ = kResumeIndex;
  focusPos_ = static_cast<float>(kResumeIndex);
  ShowPage(Page::Menu);
  UpdateSprites();
}

void PauseMenu::Close() {
  isOpen_ = false;
  pendingChoice_ = Choice::None;
  hasChosen_ = false;
}

void PauseMenu::Update(Engine::Input *input) {
  if (!isOpen_) {
    return;
  }
  timer_ += kFrameSec;
  pageTimer_ += kFrameSec;
  focusPos_ = MoveFocus(focusPos_, static_cast<float>(focused_));
  confirmPos_ = MoveFocus(confirmPos_, isConfirmYes_ ? 0.0f : 1.0f);

  if (input && !hasChosen_) {
    if (page_ == Page::Menu) {
      UpdateMenuPage(input);
    } else {
      UpdateConfirmPage(input);
    }
  }
  if (isOpen_) {
    UpdateSprites();
  }
}

PauseMenu::Choice PauseMenu::ConsumeChoice() {
  Choice choice = pendingChoice_;
  pendingChoice_ = Choice::None;
  return choice;
}

void PauseMenu::UpdateMenuPage(Engine::Input *input) {
  if (MenuInput::IsBackTriggered(input)) {
    pendingChoice_ = Choice::Resume;
    isOpen_ = false;
    return;
  }
  if (MenuInput::IsUpTriggered(input)) {
    focused_ = (focused_ + kItemCount - 1) % kItemCount;
  }
  if (MenuInput::IsDownTriggered(input)) {
    focused_ = (focused_ + 1) % kItemCount;
  }
  if (!MenuInput::IsDecideTriggered(input)) {
    return;
  }
  Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
  if (focused_ == kResumeIndex) {
    pendingChoice_ = Choice::Resume;
    isOpen_ = false;
    return;
  }
  // リトライ・拠点へ戻るは、確認を挟む（最初のカーソルは「いいえ」）
  ShowPage(Page::Confirm);
}

void PauseMenu::UpdateConfirmPage(Engine::Input *input) {
  if (MenuInput::IsBackTriggered(input)) {
    ShowPage(Page::Menu);
    return;
  }
  if (MenuInput::IsLeftTriggered(input) || MenuInput::IsRightTriggered(input) ||
      MenuInput::IsUpTriggered(input) || MenuInput::IsDownTriggered(input)) {
    isConfirmYes_ = !isConfirmYes_;
  }
  if (!MenuInput::IsDecideTriggered(input)) {
    return;
  }
  Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
  if (!isConfirmYes_) {
    ShowPage(Page::Menu);
    return;
  }
  pendingChoice_ = (focused_ == kAgainIndex) ? Choice::Again : Choice::Base;
  hasChosen_ = true;
}

void PauseMenu::ShowPage(Page page) {
  page_ = page;
  pageTimer_ = 0.0f;
  isConfirmYes_ = false;
  confirmPos_ = 1.0f;
}

void PauseMenu::UpdateSprites() {
  const float openIn = Engine::EaseOutCubic(Engine::Progress(timer_, 0.0f, config.openSec));
  const float pageIn = Engine::EaseOutCubic(Engine::Progress(pageTimer_, 0.0f, config.pageFadeSec));
  const float slide = config.plateSlide * (1.0f - openIn);
  const float left = config.contentLeft + slide;
  const float contentAlpha = openIn * pageIn;

  dim_->SetPosition({0.0f, 0.0f});
  dim_->SetSize({kScreenWidth, kScreenHeight});
  dim_->SetColor({0.0f, 0.0f, 0.0f, config.dimAlpha * openIn});
  dim_->Update(kUvTransform);

  //---- 1. 板と「一時停止」----
  plate_.Set(config.plateLeft + slide, config.plateTop, config.plateBottom, openIn);
  UiText::Place(*title_, left, config.titleY, kChoicePad, openIn);
  titleLine_->SetPosition({left, config.titleLineY});
  titleLine_->SetSize({config.contentRight - config.contentLeft, config.lineHeight});
  titleLine_->SetColor({UiColor::kGold[0], UiColor::kGold[1], UiColor::kGold[2],
                        config.lineAlpha * openIn});
  titleLine_->Update(kUvTransform);

  const Engine::Vector4 lineColor = {UiColor::kGold[0], UiColor::kGold[1],
                             UiColor::kGold[2], contentAlpha};
  if (page_ == Page::Menu) {
    //---- 2. 3 つの選択肢（下線は選んでいる物の下へ動く）----
    for (int i = 0; i < kItemCount; ++i) {
      const float y = config.itemTop + config.itemStep * static_cast<float>(i);
      const float focus = FocusWeight(focusPos_, i);
      UiText::Place(*items_[i], left, y, kChoicePad,
                Engine::Lerp(config.unfocusedAlpha, 1.0f, focus) * contentAlpha);
    }
    const int lower = std::clamp(static_cast<int>(std::floor(focusPos_)), 0, kItemCount - 1);
    const int upper = (std::min)(lower + 1, kItemCount - 1);
    const float blend = Engine::EaseInOutCubic(focusPos_ - static_cast<float>(lower));
    const float width = Engine::Lerp(UiText::InkWidth(*items_[lower], kChoicePad),
                             UiText::InkWidth(*items_[upper], kChoicePad), blend);
    underline_->SetPosition(
        {left, config.itemTop + config.itemStep * (static_cast<float>(lower) + blend) + config.underlineOffset});
    underline_->SetSize({width, config.underlineHeight});
  } else {
    //---- 3. 確認（「はい」「いいえ」は横に並べる）----
    UiText::Place(*warn_, left, config.warnY, kTextPad, contentAlpha);
    UiText::Place(*askAgain_, left, config.askY, kTextPad, contentAlpha);
    UiText::Place(*askBase_, left, config.askY, kTextPad, contentAlpha);
    const float yesWidth = UiText::InkWidth(*yes_, kChoicePad);
    const float noWidth = UiText::InkWidth(*no_, kChoicePad);
    const float noLeft = left + yesWidth + config.confirmChoiceGap;
    UiText::Place(*yes_, left, config.confirmChoiceY, kChoicePad,
              Engine::Lerp(config.unfocusedAlpha, 1.0f, 1.0f - confirmPos_) * contentAlpha);
    UiText::Place(*no_, noLeft, config.confirmChoiceY, kChoicePad,
              Engine::Lerp(config.unfocusedAlpha, 1.0f, confirmPos_) * contentAlpha);
    const float eased = Engine::EaseInOutCubic(confirmPos_);
    underline_->SetPosition(
        {Engine::Lerp(left, noLeft, eased), config.confirmChoiceY + config.underlineOffset});
    underline_->SetSize({Engine::Lerp(yesWidth, noWidth, eased), config.underlineHeight});
  }
  underline_->SetColor(lineColor);
  underline_->Update(kUvTransform);
}

void PauseMenu::Draw() {
  if (!isOpen_) {
    return;
  }
  dim_->Draw();
  plate_.Draw();
  title_->Draw();
  titleLine_->Draw();
  if (page_ == Page::Menu) {
    for (auto &item : items_) {
      item->Draw();
    }
  } else {
    warn_->Draw();
    if (focused_ == kAgainIndex) {
      askAgain_->Draw();
    } else {
      askBase_->Draw();
    }
    yes_->Draw();
    no_->Draw();
  }
  underline_->Draw();
}
