#include "StageBriefing.h"
#include "Core/GameTime.h"
#include "Framework/ConfigValue.h"
#include "Framework/MenuInput.h"
#include "Input/Input.h"
#include "Math/MathUtil.h"
#include "Sprite/Sprite.h"
#include "UiText.h"
#include <algorithm>
#include <cmath>

namespace {
const Engine::Transform kUvTransform = {
    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
const float kFrameSec = Engine::kFixedDeltaTime;
const std::string kDir = "resources/UI/Score/";
// 文字の画像の縁の余白（px）。make_intro_text.py の縁のぼかし半径 × 3
const float kTextPad = 12.0f;
const float kTitlePad = 15.0f;
const float kChoicePad = 15.0f;
const float kRankPad = 30.0f;
const float kRankImageSize = 120.0f; // ランクの文字の画像に描いた大きさ（px）
constexpr size_t kBriefScoreMaxChars = 12; // スコアの数字の最大文字数
constexpr size_t kBriefRateMaxChars = 6; // 撃墜率の数字の最大文字数
constexpr float kPercentScale = 100.0f; // 割合（0〜1）を％に変換する倍率

/// <summary>
/// 出撃前の画面の調整値（resources/config/BriefingConfig.json）
/// </summary>
struct BriefingConfig {
  //---- 配置（1280x720 の px）----
  float plateLeft = 760.0f;
  float plateTop = 40.0f;
  float plateBottom = 680.0f;
  float contentLeft = 804.0f; // 板の左端 + 中の余白 44
  float contentRight = 1236.0f; // 画面の右端 - 中の余白 44
  float plateSlide = 40.0f; // 板が現れるときに右からずれてくる量
  // 1. 空域名
  float titleY = 88.0f;
  float titleLineY = 116.0f;
  float lineHeight = 1.0f;
  float lineAlpha = 0.6f;
  // 2. 説明文（17px、行間 1.7）
  float descTop = 146.0f;
  float descFontSize = 17.0f; // 説明文の文字の大きさ（px）
  float descLineSpacing = 1.7f; // 説明文の行間（文字の大きさに対する倍率）
  // 3. ベスト
  float bestLabelY = 230.0f;
  float bestRankSize = 64.0f;
  float bestRankCenterY = 278.0f;
  float bestValueLeft = 880.0f; // スコアと撃墜率の左端
  float bestScoreY = 266.0f;
  float bestScoreSize = 30.0f;
  float bestRateY = 300.0f;
  float bestRateSize = 18.0f;
  float bestRateGap = 8.0f; // 「撃墜率」と数の間
  // 4. 次のランク
  float nextLabelY = 350.0f;
  float needTop = 380.0f;
  float needStep = 34.0f;
  float needRankSize = 22.0f;
  float needGap = 8.0f; // 文字どうしの間
  float needSize = 28.0f; // あとどれだけかの数の大きさ（px）
  // 5. 選択肢
  float choiceY = 636.0f;
  float choiceGap = 56.0f;
  float underlineOffset = 24.0f;
  float underlineHeight = 2.0f;
  float unfocusedAlpha = 0.6f;

  //---- 時間（秒）----
  float plateSec = 0.3f; // 板と空域名が現れきるまで
  float contentStart = 0.15f; // 中身が現れ始める時刻
  float contentSec = 0.25f; // 中身が現れきるまで
  float choiceStart = 0.3f; // 選択肢が現れ始める時刻
  float choiceSec = 0.25f; // 選択肢が現れきるまで（ここから選べる）
  float leaveSec = 0.2f; // 選んだあと消えきるまで
  float focusMoveSec = 0.12f;

  template <class Visitor> void Visit(Visitor &&visit) {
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
    visit("descTop", descTop);
    visit("descFontSize", descFontSize);
    visit("descLineSpacing", descLineSpacing);
    visit("bestLabelY", bestLabelY);
    visit("bestRankSize", bestRankSize);
    visit("bestRankCenterY", bestRankCenterY);
    visit("bestValueLeft", bestValueLeft);
    visit("bestScoreY", bestScoreY);
    visit("bestScoreSize", bestScoreSize);
    visit("bestRateY", bestRateY);
    visit("bestRateSize", bestRateSize);
    visit("bestRateGap", bestRateGap);
    visit("nextLabelY", nextLabelY);
    visit("needTop", needTop);
    visit("needStep", needStep);
    visit("needRankSize", needRankSize);
    visit("needGap", needGap);
    visit("needSize", needSize);
    visit("choiceY", choiceY);
    visit("choiceGap", choiceGap);
    visit("underlineOffset", underlineOffset);
    visit("underlineHeight", underlineHeight);
    visit("unfocusedAlpha", unfocusedAlpha);
    visit("plateSec", plateSec);
    visit("contentStart", contentStart);
    visit("contentSec", contentSec);
    visit("choiceStart", choiceStart);
    visit("choiceSec", choiceSec);
    visit("leaveSec", leaveSec);
    visit("focusMoveSec", focusMoveSec);
  }
};

// 出撃前の画面の調整値のファイル
const char *const kConfigPath = "resources/config/BriefingConfig.json";
// 出撃前の画面の調整値
BriefingConfig config;

/// <summary>
/// ランクの文字を、文字の左端 inkLeft・縦の中心 centerY に、大きさ size（px）で置く
/// </summary>
void PlaceRank(Engine::Sprite &sprite, float inkLeft, float centerY, float size,
               float alpha) {
  const float scale = size / kRankImageSize;
  const float inkWidth = UiText::InkWidth(sprite, kRankPad) * scale;
  sprite.SetPosition({inkLeft + inkWidth * 0.5f, centerY});
  sprite.SetScale({scale, scale});
  sprite.SetColor({1.0f, 1.0f, 1.0f, alpha});
  sprite.Update(kUvTransform);
}
} // namespace

void StageBriefing::LoadConfig() { LoadConfigFile(kConfigPath, config); }

void StageBriefing::DrawConfigImGui() { ::DrawConfigImGui(kConfigPath, config); }

StageBriefing::StageBriefing() = default;

StageBriefing::~StageBriefing() = default;

void StageBriefing::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  const Engine::Vector2 kLeftCenter = {0.0f, 0.5f};
  const Engine::Vector2 kCenter = {0.5f, 0.5f};

  plate_.Initialize(spriteRenderer);
  title_ = Engine::Sprite::Create(spriteRenderer, "resources/UI/GameOver/route_title.png", kLeftCenter);
  titleLine_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);
  for (size_t i = 0; i < descLines_.size(); ++i) {
    descLines_[i] =
        Engine::Sprite::Create(spriteRenderer, kDir + "brief_desc" + std::to_string(i) + ".png", kLeftCenter);
  }
  bestLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_best.png", kLeftCenter);
  noRecord_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_no_record.png", kLeftCenter);
  bestRank_ = Engine::Sprite::Create(spriteRenderer, GetRankTexturePath(Rank::C), kCenter);
  bestScore_.Initialize(spriteRenderer, DigitText::Style::Gold, kBriefScoreMaxChars);
  bestKillRateLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_kill_rate.png", kLeftCenter);
  bestKillRate_.Initialize(spriteRenderer, DigitText::Style::Pale, kBriefRateMaxChars);
  nextLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_next.png", kLeftCenter);
  needScoreLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_need_score.png", kLeftCenter);
  needRateLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_need_rate.png", kLeftCenter);
  for (NeedRow &row : needRows_) {
    row.digits.Initialize(spriteRenderer, DigitText::Style::Gold, kBriefScoreMaxChars);
    row.rank = Engine::Sprite::Create(spriteRenderer, GetRankTexturePath(Rank::C), kCenter);
    row.until = Engine::Sprite::Create(spriteRenderer, kDir + "brief_until.png", kLeftCenter);
  }
  sortie_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_sortie.png", kLeftCenter);
  back_ = Engine::Sprite::Create(spriteRenderer, kDir + "brief_back.png", kLeftCenter);
  underline_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);
}

void StageBriefing::Start(const std::string &stageName,
                          const ScoreConfig &config) {
  isActive_ = true;
  isLeaving_ = false;
  timer_ = 0.0f;
  leaveTimer_ = 0.0f;
  pendingChoice_ = Choice::None;
  focused_ = Choice::Sortie;
  focusPos_ = 0.0f;

  record_ = StageRecord::Load(stageName);
  bestRank_->ChangeTexture(GetRankTexturePath(record_.bestRank));

  // 次のランク（ベストの総合ランクの 1 つ上）まで、スコアと撃墜率があとどれだけ要るか
  for (NeedRow &row : needRows_) {
    row.isShown = false;
  }
  if (record_.hasRecord && record_.bestRank != Rank::S) {
    const Rank next = static_cast<Rank>(static_cast<int>(record_.bestRank) + 1);
    const int scoreNeed = config.GetScoreBorder(next) - record_.bestScore;
    // ％は切り上げ（あと 4.2% なら 5%）
    const float kPercentEpsilon = 0.0001f;
    const int rateNeed = static_cast<int>(std::ceil(
        (config.GetKillRateBorder(next) - record_.bestKillRate) * kPercentScale -
        kPercentEpsilon));
    int rowIndex = 0;
    if (scoreNeed > 0) {
      NeedRow &row = needRows_[rowIndex++];
      row.isShown = true;
      row.isScore = true;
      row.text = DigitText::FormatNumber(scoreNeed);
    }
    if (rateNeed > 0) {
      NeedRow &row = needRows_[rowIndex++];
      row.isShown = true;
      row.isScore = false;
      row.text = std::to_string(rateNeed) + "%";
    }
    for (NeedRow &row : needRows_) {
      row.rank->ChangeTexture(GetRankTexturePath(next));
    }
  }
  UpdateSprites();
}

void StageBriefing::Update(Engine::Input *input) {
  if (!isActive_) {
    return;
  }
  timer_ += kFrameSec;
  if (isLeaving_) {
    leaveTimer_ += kFrameSec;
    if (leaveTimer_ >= config.leaveSec) {
      isActive_ = false;
    }
    UpdateSprites();
    return;
  }

  // 下線を、選んでいる方へ動かす
  const float focusTarget = (focused_ == Choice::Sortie) ? 0.0f : 1.0f;
  const float focusStep = kFrameSec / config.focusMoveSec;
  focusPos_ += std::clamp(focusTarget - focusPos_, -focusStep, focusStep);

  if (input) {
    const float readySec = config.choiceStart + config.choiceSec;
    if (timer_ < readySec) {
      // 現れきる前に決定を押すと、現れきった所まで飛ばす（その押下では選ばない）
      if (MenuInput::IsDecideTriggered(input)) {
        timer_ = readySec;
      }
    } else {
      if (MenuInput::IsLeftTriggered(input) ||
          MenuInput::IsRightTriggered(input) ||
          MenuInput::IsUpTriggered(input) || MenuInput::IsDownTriggered(input)) {
        focused_ = (focused_ == Choice::Sortie) ? Choice::Back : Choice::Sortie;
      }
      if (MenuInput::IsDecideTriggered(input)) {
        pendingChoice_ = focused_;
        isLeaving_ = true;
        leaveTimer_ = 0.0f;
      }
    }
  }
  UpdateSprites();
}

StageBriefing::Choice StageBriefing::ConsumeChoice() {
  Choice choice = pendingChoice_;
  pendingChoice_ = Choice::None;
  return choice;
}

void StageBriefing::UpdateSprites() {
  const float t = timer_;
  const float leave = 1.0f - Engine::Progress(leaveTimer_, 0.0f, config.leaveSec);
  const float plateIn = Engine::EaseOutCubic(Engine::Progress(t, 0.0f, config.plateSec));
  const float slide = config.plateSlide * (1.0f - plateIn);
  const float plateAlpha = plateIn * leave;
  const float contentAlpha =
      Engine::EaseOutCubic(Engine::Progress(t, config.contentStart, config.contentSec)) * leave;
  const float choiceAlpha =
      Engine::EaseOutCubic(Engine::Progress(t, config.choiceStart, config.choiceSec)) * leave;
  const float left = config.contentLeft + slide;

  //---- 1. 空域名 ----
  plate_.Set(config.plateLeft + slide, config.plateTop, config.plateBottom, plateAlpha);
  UiText::Place(*title_, left, config.titleY, kTitlePad, plateAlpha);
  titleLine_->SetPosition({left, config.titleLineY});
  titleLine_->SetSize({config.contentRight - config.contentLeft, config.lineHeight});
  titleLine_->SetColor({UiColor::kGold[0], UiColor::kGold[1],
                        UiColor::kGold[2], config.lineAlpha * plateAlpha});
  titleLine_->Update(kUvTransform);

  //---- 2. 説明文 ----
  for (size_t i = 0; i < descLines_.size(); ++i) {
    UiText::Place(*descLines_[i], left,
              config.descTop + (config.descFontSize * config.descLineSpacing) * static_cast<float>(i), kTextPad,
              contentAlpha);
  }

  //---- 3. ベスト ----
  UiText::Place(*bestLabel_, left, config.bestLabelY, kTextPad, contentAlpha);
  UiText::Place(*noRecord_, left, config.bestScoreY, kTextPad, contentAlpha);
  PlaceRank(*bestRank_, left, config.bestRankCenterY, config.bestRankSize, contentAlpha);
  const float valueLeft = config.bestValueLeft + slide;
  const Engine::Vector4 contentColor = {1.0f, 1.0f, 1.0f, contentAlpha};
  bestScore_.Set(DigitText::FormatNumber(record_.bestScore),
                 {valueLeft, config.bestScoreY}, config.bestScoreSize, 0.0f, contentColor);
  UiText::Place(*bestKillRateLabel_, valueLeft, config.bestRateY, kTextPad,
            contentAlpha);
  const int bestPercent =
      static_cast<int>(std::floor(record_.bestKillRate * kPercentScale));
  bestKillRate_.Set(
      std::to_string(bestPercent) + "%",
      {valueLeft + UiText::InkWidth(*bestKillRateLabel_, kTextPad) + config.bestRateGap,
       config.bestRateY},
      config.bestRateSize, 0.0f, contentColor);

  //---- 4. 次のランク ----
  UiText::Place(*nextLabel_, left, config.nextLabelY, kTextPad, contentAlpha);
  for (size_t i = 0; i < needRows_.size(); ++i) {
    NeedRow &row = needRows_[i];
    if (!row.isShown) {
      continue;
    }
    const float y = config.needTop + config.needStep * static_cast<float>(i);
    PlaceRank(*row.rank, left, y, config.needRankSize, contentAlpha);
    float x = left + UiText::InkWidth(*row.rank, kRankPad) * config.needRankSize /
                         kRankImageSize +
              config.needGap;
    UiText::Place(*row.until, x, y, kTextPad, contentAlpha);
    x += UiText::InkWidth(*row.until, kTextPad) + config.needGap * 2.0f;
    Engine::Sprite &label = row.isScore ? *needScoreLabel_ : *needRateLabel_;
    UiText::Place(label, x, y, kTextPad, contentAlpha);
    x += UiText::InkWidth(label, kTextPad) + config.needGap;
    row.digits.Set(row.text, {x, y}, config.needSize, 0.0f, contentColor);
  }

  //---- 5. 選択肢 ----
  const float sortieWidth = UiText::InkWidth(*sortie_, kChoicePad);
  const float backWidth = UiText::InkWidth(*back_, kChoicePad);
  const float backLeft = left + sortieWidth + config.choiceGap;
  UiText::Place(*sortie_, left, config.choiceY, kChoicePad,
            Engine::Lerp(config.unfocusedAlpha, 1.0f, 1.0f - focusPos_) * choiceAlpha);
  UiText::Place(*back_, backLeft, config.choiceY, kChoicePad,
            Engine::Lerp(config.unfocusedAlpha, 1.0f, focusPos_) * choiceAlpha);
  const float eased = Engine::EaseInOutCubic(focusPos_);
  underline_->SetPosition(
      {Engine::Lerp(left, backLeft, eased), config.choiceY + config.underlineOffset});
  underline_->SetSize({Engine::Lerp(sortieWidth, backWidth, eased), config.underlineHeight});
  underline_->SetColor({UiColor::kGold[0], UiColor::kGold[1],
                        UiColor::kGold[2], choiceAlpha});
  underline_->Update(kUvTransform);
}

void StageBriefing::Draw() {
  if (!isActive_) {
    return;
  }
  plate_.Draw();
  title_->Draw();
  titleLine_->Draw();
  for (auto &line : descLines_) {
    line->Draw();
  }
  bestLabel_->Draw();
  if (!record_.hasRecord) {
    noRecord_->Draw();
  } else {
    // 記録があるときだけ、ベストと次のランクを出す
    bestRank_->Draw();
    bestScore_.Draw();
    bestKillRateLabel_->Draw();
    bestKillRate_.Draw();
    if (needRows_[0].isShown) {
      nextLabel_->Draw();
      for (NeedRow &row : needRows_) {
        if (!row.isShown) {
          continue;
        }
        row.rank->Draw();
        row.until->Draw();
        (row.isScore ? needScoreLabel_ : needRateLabel_)->Draw();
        row.digits.Draw();
      }
    }
  }
  underline_->Draw();
  sortie_->Draw();
  back_->Draw();
}
