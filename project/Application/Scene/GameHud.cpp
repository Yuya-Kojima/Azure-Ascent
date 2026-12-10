#include "GameHud.h"
#include "Core/GameTime.h"
#include "Core/WindowSystem.h"
#include "Actor/Boss.h"
#include "Actor/Player.h"
#include "Audio/SoundManager.h"
#include "Framework/ConfigValue.h"
#include "Math/MathUtil.h"
#include "Scene/UiPlate.h"
#include "Score/ScoreKeeper.h"
#include "Sprite/Sprite.h"
#include <algorithm>
#include <cmath>

namespace {
const Engine::Transform kUvTransform = {
    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
const float kFrameSec = Engine::kFixedDeltaTime;
const float kScreenWidth = Engine::WindowSystem::kClientWidthF;
const float kScreenHeight = Engine::WindowSystem::kClientHeightF;
const std::string kDir = "resources/UI/Score/";
// 文字の画像の縁の余白（px）。make_intro_text.py の縁のぼかし半径 × 3
const float kTextPad = 12.0f;
const float kMaxLockWordPad = 18.0f;
// 締めの音（ロック音を 1 オクターブ上のド・ミで重ねる）
const float kCardChordPitches[2] = {2.0f, 2.5198f};
constexpr size_t kScoreMaxChars = 12; // スコアの数字の最大文字数（文字）
constexpr size_t kPopupMaxChars = 8; // 得点の文字・最大ロックのカードの数字の最大文字数（文字）

/// <summary>
/// HUD の調整値（resources/config/HudConfig.json）
/// </summary>
struct HudConfig {
  //---- HP（左下）----
  float hpLeft = 40.0f;
  float hpCenterY = 672.0f;
  float hpWidth = 280.0f;
  float hpHeight = 12.0f;
  // 表示している HP が本当の HP へ近づく速さ（1 秒あたりの割合）
  float hpFollowRate = 6.0f;

  //---- スコア（右下）----
  float scoreRightMargin = 40.0f; // 画面の右端から数字の右端まで（px）
  float scoreBottomMargin = 30.0f; // 画面の下端から数字の下端まで（px）
  float scoreSize = 40.0f; // 数字の大きさ（px）
  float scoreLabelGap = 12.0f; // 「スコア」と数字の間（px）
  float scoreLabelSize = 18.0f; // 「スコア」の文字の大きさ（px）
  // 数え上げ: 1 フレームに残りの差のこの割合だけ近づく（最低 1 点）
  float scoreCountRate = 0.15f;

  //---- ロック数（照準の下）----
  float lockOffsetY = 46.0f; // 照準の中心から印の並びの中心まで
  float lockSpacing = 14.0f; // 印の間隔（中心どうし、px）
  float lockFadeSec = 0.12f; // 現れる・消えるまでの時間（秒）
  float lockPopSec = 0.18f; // ロックした印が大きくなってから戻るまで（秒）
  float lockPopScale = 0.6f; // ロックした瞬間に大きくなる量（1 に足す倍率）
  Engine::Vector3 lockColor = {1.0f, 0.25f, 0.25f}; // ロックした印の色

  //---- 得点 ----
  float popupBaseSize = 22.0f; // 1 体の文字の大きさ（px）
  float popupSizePerKill = 4.0f; // 1 体増えるごとに大きくする量（px）
  float popupOffsetY = -28.0f; // 倒した敵の位置からずらす量（px、上が負）
  float popupRise = 22.0f; // 消えるまでに上がる量（px）
  float popupSec = 0.9f; // 出ている時間（秒）
  float popupFadeInSec = 0.06f;
  float popupFadeOutSec = 0.3f;
  float popupPopScale = 0.35f; // 出た瞬間に大きくなる量（1 に足す倍率）
  float popupPopSec = 0.15f;
  // 最大ロックのカード
  float cardSec = 1.6f;
  float cardDigitSize = 54.0f;
  float cardLineWidth = 180.0f;
  float cardLineHeight = 1.0f;
  float cardWordOffsetY = -26.0f; // 線から言葉の縦の中心まで
  float cardDigitOffsetY = 32.0f; // 線から得点の縦の中心まで
  float cardMargin = 120.0f; // 画面の端から離す量（px）

  //---- ボスの体力（上の真ん中）----
  float bossWidth = 400.0f;
  float bossHeight = 10.0f;
  float bossTop = 52.0f;
  float bossLabelCenterY = 34.0f;
  float bossFadeSec = 0.4f;

  //---- バー ----
  float barBaseAlpha = 0.72f; // 暗い下地の不透明度
  float barFrameAlpha = 0.8f; // 金の枠の不透明度
  float barInset = 2.0f; // 枠から中身までの隙間（px）

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("hpLeft", hpLeft);
    visit("hpCenterY", hpCenterY);
    visit("hpWidth", hpWidth);
    visit("hpHeight", hpHeight);
    visit("hpFollowRate", hpFollowRate);
    visit("scoreRightMargin", scoreRightMargin);
    visit("scoreBottomMargin", scoreBottomMargin);
    visit("scoreSize", scoreSize);
    visit("scoreLabelGap", scoreLabelGap);
    visit("scoreLabelSize", scoreLabelSize);
    visit("scoreCountRate", scoreCountRate);
    visit("lockOffsetY", lockOffsetY);
    visit("lockSpacing", lockSpacing);
    visit("lockFadeSec", lockFadeSec);
    visit("lockPopSec", lockPopSec);
    visit("lockPopScale", lockPopScale);
    visit("lockColor", lockColor);
    visit("popupBaseSize", popupBaseSize);
    visit("popupSizePerKill", popupSizePerKill);
    visit("popupOffsetY", popupOffsetY);
    visit("popupRise", popupRise);
    visit("popupSec", popupSec);
    visit("popupFadeInSec", popupFadeInSec);
    visit("popupFadeOutSec", popupFadeOutSec);
    visit("popupPopScale", popupPopScale);
    visit("popupPopSec", popupPopSec);
    visit("cardSec", cardSec);
    visit("cardDigitSize", cardDigitSize);
    visit("cardLineWidth", cardLineWidth);
    visit("cardLineHeight", cardLineHeight);
    visit("cardWordOffsetY", cardWordOffsetY);
    visit("cardDigitOffsetY", cardDigitOffsetY);
    visit("cardMargin", cardMargin);
    visit("bossWidth", bossWidth);
    visit("bossHeight", bossHeight);
    visit("bossTop", bossTop);
    visit("bossLabelCenterY", bossLabelCenterY);
    visit("bossFadeSec", bossFadeSec);
    visit("barBaseAlpha", barBaseAlpha);
    visit("barFrameAlpha", barFrameAlpha);
    visit("barInset", barInset);
  }
};

// HUD の調整値のファイル
const char *const kConfigPath = "resources/config/HudConfig.json";
// HUD の調整値
HudConfig config;

Engine::Vector4 ToColor(const float color[3], float alpha) {
  return {color[0], color[1], color[2], alpha};
}
} // namespace

void GameHud::LoadConfig() { LoadConfigFile(kConfigPath, config); }

void GameHud::DrawConfigImGui() { ::DrawConfigImGui(kConfigPath, config); }

GameHud::GameHud() = default;

GameHud::~GameHud() = default;

void GameHud::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  const Engine::Vector2 kLeftCenter = {0.0f, 0.5f};
  const Engine::Vector2 kCenter = {0.5f, 0.5f};

  InitializeBar(hpBar_, spriteRenderer);
  scoreLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "hud_score.png", kLeftCenter);
  scoreDigits_.Initialize(spriteRenderer, DigitText::Style::Gold, kScoreMaxChars);
  for (int i = 0; i < kLockMarkCount; ++i) {
    lockOnMarks_[i] = Engine::Sprite::Create(spriteRenderer, kDir + "lock_on.png", kCenter);
    lockOffMarks_[i] = Engine::Sprite::Create(spriteRenderer, kDir + "lock_off.png", kCenter);
  }
  for (Popup &popup : popups_) {
    popup.digits = std::make_unique<DigitText>();
    popup.digits->Initialize(spriteRenderer, DigitText::Style::Glow, kPopupMaxChars);
  }
  maxLockWord_ = Engine::Sprite::Create(spriteRenderer, kDir + "max_lock_word.png", kCenter);
  maxLockLine_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kCenter);
  maxLockDigits_.Initialize(spriteRenderer, DigitText::Style::Glow, kPopupMaxChars);
  InitializeBar(bossBar_, spriteRenderer);
  bossLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "hud_boss.png", kLeftCenter);
  Reset();
}

void GameHud::Reset() {
  shownHpRatio_ = 1.0f;
  shownScore_ = 0.0f;
  lockPopTimers_.fill(config.lockPopSec);
  lockCount_ = 0;
  lockAlpha_ = 0.0f;
  for (Popup &popup : popups_) {
    popup.isActive = false;
  }
  maxLockCard_.isActive = false;
  isBossShown_ = false;
  bossAlpha_ = 0.0f;
  shownBossRatio_ = 1.0f;
}

void GameHud::Update(const Player &player, ScoreKeeper &scoreKeeper,
                     const Boss *boss, const Engine::Matrix4x4 &viewProjection,
                     float alpha) {
  alpha_ = alpha;
  UpdateHpBar(player);
  UpdateScore(scoreKeeper.GetScore());
  UpdateLockMarks(player);
  UpdatePopups(scoreKeeper, viewProjection);
  UpdateBossBar(boss);
}

void GameHud::UpdateHpBar(const Player &player) {
  const float ratio =
      std::clamp(static_cast<float>(player.GetHp()) /
                     static_cast<float>(player.GetMaxHp()),
                 0.0f, 1.0f);
  shownHpRatio_ += (ratio - shownHpRatio_) *
                   (std::min)(config.hpFollowRate * kFrameSec, 1.0f);
  PlaceBar(hpBar_, config.hpLeft, config.hpCenterY - config.hpHeight * 0.5f, config.hpWidth,
           config.hpHeight, shownHpRatio_, UiColor::kCyan, alpha_);
}

void GameHud::UpdateScore(int score) {
  // 本当のスコアまで数え上げる
  const float diff = static_cast<float>(score) - shownScore_;
  if (diff > 0.0f) {
    shownScore_ += (std::min)(diff, (std::max)(diff * config.scoreCountRate, 1.0f));
  } else {
    shownScore_ = static_cast<float>(score);
  }
  const std::string text =
      DigitText::FormatNumber(static_cast<int>(shownScore_));
  const Engine::Vector4 white = {1.0f, 1.0f, 1.0f, alpha_};
  scoreDigits_.Set(text, {(kScreenWidth - config.scoreRightMargin), (kScreenHeight - config.scoreBottomMargin - config.scoreSize * 0.5f)}, config.scoreSize, 1.0f,
                   white);
  // 「スコア」は数字の左に、下をそろえて置く
  const float labelRight =
      (kScreenWidth - config.scoreRightMargin) - scoreDigits_.GetWidth(text, config.scoreSize) - config.scoreLabelGap;
  const float labelWidth = scoreLabel_->GetSize().x - kTextPad * 2.0f;
  scoreLabel_->SetPosition(
      {labelRight - labelWidth - kTextPad, (kScreenHeight - config.scoreBottomMargin - config.scoreLabelSize * 0.5f)});
  scoreLabel_->SetColor(white);
  scoreLabel_->Update(kUvTransform);
}

void GameHud::UpdateLockMarks(const Player &player) {
  const int count = (std::min)(player.GetLockingCount(), kLockMarkCount);
  // 新しくロックした印を大きくする
  for (int i = lockCount_; i < count; ++i) {
    lockPopTimers_[i] = 0.0f;
  }
  lockCount_ = count;
  for (float &timer : lockPopTimers_) {
    timer = (std::min)(timer + kFrameSec, config.lockPopSec);
  }

  // ロック中だけ現す（撃つとロックが消えるので一緒に消える）
  const bool isShown = player.IsLockOnMode() || count > 0;
  const float step = config.lockFadeSec > 0.0f ? kFrameSec / config.lockFadeSec : 1.0f;
  lockAlpha_ = std::clamp(lockAlpha_ + (isShown ? step : -step), 0.0f, 1.0f);

  const Engine::Vector2 reticle = player.GetReticlePosition();
  const float y = reticle.y + config.lockOffsetY;
  const float left =
      reticle.x - config.lockSpacing * static_cast<float>(kLockMarkCount - 1) * 0.5f;
  const float alpha = lockAlpha_ * alpha_;
  for (int i = 0; i < kLockMarkCount; ++i) {
    const Engine::Vector2 pos = {left + config.lockSpacing * static_cast<float>(i), y};
    const float pop =
        1.0f + config.lockPopScale * (1.0f - Engine::EaseOutCubic(lockPopTimers_[i] / config.lockPopSec));
    lockOnMarks_[i]->SetPosition(pos);
    lockOnMarks_[i]->SetScale({pop, pop});
    lockOnMarks_[i]->SetColor(Engine::Vector4{config.lockColor.x, config.lockColor.y, config.lockColor.z, alpha});
    lockOnMarks_[i]->Update(kUvTransform);
    lockOffMarks_[i]->SetPosition(pos);
    lockOffMarks_[i]->SetColor({1.0f, 1.0f, 1.0f, alpha});
    lockOffMarks_[i]->Update(kUvTransform);
  }
}

void GameHud::UpdatePopups(ScoreKeeper &scoreKeeper,
                           const Engine::Matrix4x4 &viewProjection) {
  // 点が決まった射撃ごとに、空いている枠へ文字を出す（8 体は最大ロックのカード）
  for (const ScoreKeeper::ScoreEvent &event : scoreKeeper.ConsumeEvents()) {
    const std::string text = DigitText::FormatNumber(event.points);
    if (event.kills >= ScoreKeeper::kMaxLockKills) {
      maxLockCard_ = {true, event.position, text, 0.0f};
      for (float pitch : kCardChordPitches) {
        Engine::SoundManager::GetInstance()->PlaySE("lockon", 1.0f, pitch);
      }
      continue;
    }
    Popup *slot = &popups_[0];
    for (Popup &popup : popups_) {
      if (!popup.isActive) {
        slot = &popup;
        break;
      }
      // 空きがなければ、いちばん古い文字を使い回す
      if (popup.timer > slot->timer) {
        slot = &popup;
      }
    }
    slot->isActive = true;
    slot->worldPosition = event.position;
    slot->text = text;
    slot->size = config.popupBaseSize +
                 config.popupSizePerKill * static_cast<float>(event.kills - 1);
    slot->timer = 0.0f;
  }

  for (Popup &popup : popups_) {
    if (!popup.isActive) {
      continue;
    }
    popup.timer += kFrameSec;
    if (popup.timer >= config.popupSec) {
      popup.isActive = false;
      continue;
    }
    const Engine::Vector2 screen =
        Engine::WorldToScreen(popup.worldPosition, viewProjection, kScreenWidth,
                      kScreenHeight);
    const float t = popup.timer;
    const float alpha =
        Engine::Progress(t, 0.0f, config.popupFadeInSec) *
        (1.0f - Engine::Progress(t, config.popupSec - config.popupFadeOutSec, config.popupFadeOutSec)) *
        alpha_;
    const float pop =
        1.0f + config.popupPopScale * (1.0f - Engine::EaseOutCubic(Engine::Progress(t, 0.0f, config.popupPopSec)));
    const float rise = config.popupRise * Engine::EaseOutCubic(Engine::Progress(t, 0.0f, config.popupSec));
    popup.digits->Set(popup.text,
                      {screen.x, screen.y + config.popupOffsetY - rise},
                      popup.size * pop, 0.5f, {1.0f, 1.0f, 1.0f, alpha});
  }

  if (maxLockCard_.isActive) {
    maxLockCard_.timer += kFrameSec;
    if (maxLockCard_.timer >= config.cardSec) {
      maxLockCard_.isActive = false;
    } else {
      Engine::Vector2 screen = Engine::WorldToScreen(maxLockCard_.worldPosition,
                                     viewProjection, kScreenWidth,
                                     kScreenHeight);
      // カードが画面からはみ出さないよう、端から離す
      screen.x = std::clamp(screen.x, config.cardMargin, kScreenWidth - config.cardMargin);
      screen.y = std::clamp(screen.y, config.cardMargin, kScreenHeight - config.cardMargin);
      const float t = maxLockCard_.timer;
      const float alpha =
          Engine::Progress(t, 0.0f, config.popupFadeInSec) *
          (1.0f - Engine::Progress(t, config.cardSec - config.popupFadeOutSec, config.popupFadeOutSec)) *
          alpha_;
      const float pop = 1.0f + config.popupPopScale *
                                   (1.0f - Engine::EaseOutCubic(Engine::Progress(t, 0.0f, config.popupPopSec)));
      // 線は真ん中から左右へ伸びる
      const float lineWidth =
          config.cardLineWidth * Engine::EaseOutCubic(Engine::Progress(t, 0.0f, config.popupPopSec * 2.0f));
      maxLockLine_->SetPosition(screen);
      maxLockLine_->SetSize({lineWidth, config.cardLineHeight});
      maxLockLine_->SetColor(ToColor(UiColor::kGold, alpha));
      maxLockLine_->Update(kUvTransform);
      maxLockWord_->SetPosition({screen.x, screen.y + config.cardWordOffsetY});
      maxLockWord_->SetColor({1.0f, 1.0f, 1.0f, alpha});
      maxLockWord_->Update(kUvTransform);
      maxLockDigits_.Set(maxLockCard_.text,
                         {screen.x, screen.y + config.cardDigitOffsetY},
                         config.cardDigitSize * pop, 0.5f, {1.0f, 1.0f, 1.0f, alpha});
    }
  }
}

void GameHud::UpdateBossBar(const Boss *boss) {
  const bool isAlive = boss && !boss->IsDead();
  if (isAlive && !isBossShown_) {
    isBossShown_ = true;
    shownBossRatio_ = 1.0f;
  }
  const float step = config.bossFadeSec > 0.0f ? kFrameSec / config.bossFadeSec : 1.0f;
  bossAlpha_ = std::clamp(bossAlpha_ + (isAlive ? step : -step), 0.0f, 1.0f);
  if (isAlive && boss->GetMaxHP() > 0) {
    const float ratio = std::clamp(static_cast<float>(boss->GetHP()) /
                                       static_cast<float>(boss->GetMaxHP()),
                                   0.0f, 1.0f);
    shownBossRatio_ += (ratio - shownBossRatio_) *
                       (std::min)(config.hpFollowRate * kFrameSec, 1.0f);
  }
  const float alpha = bossAlpha_ * alpha_;
  const float left = (kScreenWidth - config.bossWidth) * 0.5f;
  PlaceBar(bossBar_, left, config.bossTop, config.bossWidth, config.bossHeight, shownBossRatio_,
           UiColor::kBossRed, alpha);
  bossLabel_->SetPosition({left - kTextPad, config.bossLabelCenterY});
  bossLabel_->SetColor({1.0f, 1.0f, 1.0f, alpha});
  bossLabel_->Update(kUvTransform);
}

void GameHud::InitializeBar(Bar &bar, Engine::SpriteRenderer *spriteRenderer) {
  auto create = [spriteRenderer]() {
    return Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", {0.0f, 0.0f});
  };
  bar.base = create();
  for (auto &edge : bar.frame) {
    edge = create();
  }
  bar.fill = create();
}

void GameHud::PlaceBar(Bar &bar, float left, float top, float width,
                       float height, float ratio, const float fillColor[3],
                       float alpha) {
  auto place = [](Engine::Sprite &sprite, Engine::Vector2 pos, Engine::Vector2 size,
                  const Engine::Vector4 &color) {
    sprite.SetPosition(pos);
    sprite.SetSize(size);
    sprite.SetColor(color);
    sprite.Update(kUvTransform);
  };
  const float kLine = 1.0f;
  place(*bar.base, {left, top}, {width, height},
        ToColor(UiColor::kPlate, config.barBaseAlpha * alpha));
  const Engine::Vector4 frameColor = ToColor(UiColor::kGold, config.barFrameAlpha * alpha);
  place(*bar.frame[0], {left, top}, {width, kLine}, frameColor);
  place(*bar.frame[1], {left, top + height - kLine}, {width, kLine},
        frameColor);
  place(*bar.frame[2], {left, top}, {kLine, height}, frameColor);
  place(*bar.frame[3], {left + width - kLine, top}, {kLine, height},
        frameColor);
  const float innerWidth = width - config.barInset * 2.0f;
  place(*bar.fill, {left + config.barInset, top + config.barInset},
        {innerWidth * std::clamp(ratio, 0.0f, 1.0f), height - config.barInset * 2.0f},
        ToColor(fillColor, alpha));
}

void GameHud::DrawBar(const Bar &bar) {
  bar.base->Draw();
  bar.fill->Draw();
  for (auto &edge : bar.frame) {
    edge->Draw();
  }
}

void GameHud::Draw() {
  if (alpha_ <= 0.0f) {
    return;
  }
  DrawBar(hpBar_);
  scoreLabel_->Draw();
  scoreDigits_.Draw();
  if (bossAlpha_ > 0.0f) {
    DrawBar(bossBar_);
    bossLabel_->Draw();
  }
  if (lockAlpha_ > 0.0f) {
    for (int i = 0; i < kLockMarkCount; ++i) {
      if (i < lockCount_) {
        lockOnMarks_[i]->Draw();
      } else {
        lockOffMarks_[i]->Draw();
      }
    }
  }
  for (Popup &popup : popups_) {
    if (popup.isActive) {
      popup.digits->Draw();
    }
  }
  if (maxLockCard_.isActive) {
    maxLockLine_->Draw();
    maxLockWord_->Draw();
    maxLockDigits_.Draw();
  }
}
