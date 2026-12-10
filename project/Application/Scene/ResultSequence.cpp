#include "ResultSequence.h"
#include "Core/GameTime.h"
#include "Framework/ConfigValue.h"
#include "Framework/MenuInput.h"
#include "Input/Input.h"
#include "Math/MathUtil.h"
#include "Sprite/Sprite.h"
#include "UiText.h"
#include <algorithm>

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
constexpr float kRowLineCount = 4.0f; // 内訳の行の数（行）
constexpr size_t kCountMaxChars = 6; // 内訳の数の補足・撃墜率の数字の最大文字数（文字）
constexpr size_t kNumberMaxChars = 12; // 点数・撃墜数・ベストの数字の最大文字数（文字）

/// <summary>
/// リザルトの画面の調整値（resources/config/ResultConfig.json）
/// </summary>
struct ResultConfig {
  //---- 配置（1280x720 の px）----
  float plateLeft = 700.0f;
  float plateTop = 40.0f;
  float plateBottom = 680.0f;
  float contentLeft = 744.0f; // 板の左端 + 中の余白 44
  float contentRight = 1236.0f; // 画面の右端 - 中の余白 44
  float plateSlide = 40.0f; // 板が現れるときに右からずれてくる量
  // 1. 空域名
  float titleY = 88.0f;
  float reclaimGap = 12.0f; // 空域名と「奪還」の間
  float titleLineY = 116.0f;
  float lineHeight = 1.0f;
  float lineAlpha = 0.6f;
  // 2. 内訳
  float rowTop = 150.0f;
  float rowStep = 40.0f;
  float rowCountRight = 960.0f; // 数の補足（「40」）の右端
  float rowUnitGap = 6.0f; // 数の補足と「体」「回」の間
  float rowCountSize = 20.0f;
  float rowPointsSize = 26.0f;
  // 3. 細い線
  float dividerY = 306.0f;
  // 4. スコアと撃墜率
  float scoreY = 340.0f;
  float killRateY = 384.0f;
  float totalNumberSize = 32.0f;
  float smallRankSize = 30.0f;
  float smallRankRightInset = 12.0f; // ランクの小さい文字の中心を、中身の右端から左へ離す量
  float totalNumberRightInset = 40.0f; // スコアの数の右端を、中身の右端から左へ離す量
  float killCountRight = 1060.0f; // 「36 / 40」の右端
  // 5. 総合ランク
  float totalLabelY = 430.0f;
  float totalRankCenterY = 505.0f;
  float bestLeft = 880.0f;
  float bestUpdateY = 482.0f;
  float bestRowY = 518.0f;
  float bestDigitGap = 10.0f;
  float bestDigitSize = 20.0f;
  // 6. ヒント
  float hintLabelY = 568.0f;
  float hintY = 594.0f;
  // 7. 選択肢
  float choiceY = 646.0f;
  float choiceGap = 56.0f; // 2 つの選択肢の間
  float underlineOffset = 22.0f; // 選択肢の縦の中心から下線まで
  float underlineHeight = 2.0f;
  float unfocusedAlpha = 0.6f;

  //---- 時間（秒）----
  float plateSec = 0.35f; // 板と空域名が現れきるまで
  float rowStart = 0.5f; // 内訳の 1 行目が出る時刻
  float rowInterval = 0.35f; // 内訳の行の間隔
  float fadeSec = 0.15f; // 1 つの物が現れきるまで
  float rowCountSec = 0.3f; // 内訳の点を数え上げる時間
  float scoreCountSec = 0.5f; // スコアを数え上げる時間
  float killCountSec = 0.4f; // 撃墜率を数え上げる時間
  float stampSec = 0.2f; // ランクの文字が大きく出てから落ち着くまで
  float stampScale = 0.6f; // ランクの文字が出た瞬間に大きくなる量（1 に足す倍率）
  float totalStampSec = 0.3f;
  float totalStampScale = 0.8f;
  float focusMoveSec = 0.12f; // 下線がもう一方へ移りきるまで
  // 出る時刻
  float scoreDelay = 0.1f; // 内訳が出そろってからスコアが出るまで
  float killRateDelay = 0.3f; // スコアを数え終えてから撃墜率が出るまで
  float totalDelay = 0.4f; // 撃墜率を数え終えてから総合ランクが出るまで
  float bestDelay = 0.5f; // 総合ランクが出てからベストが出るまで
  float hintDelay = 0.35f; // ベストが出てからヒントが出るまで
  float choiceDelay = 0.35f; // ヒントが出てから選択肢が出るまで
  float choiceFadeSec = 0.3f;

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("plateLeft", plateLeft);
    visit("plateTop", plateTop);
    visit("plateBottom", plateBottom);
    visit("contentLeft", contentLeft);
    visit("contentRight", contentRight);
    visit("plateSlide", plateSlide);
    visit("titleY", titleY);
    visit("reclaimGap", reclaimGap);
    visit("titleLineY", titleLineY);
    visit("lineHeight", lineHeight);
    visit("lineAlpha", lineAlpha);
    visit("rowTop", rowTop);
    visit("rowStep", rowStep);
    visit("rowCountRight", rowCountRight);
    visit("rowUnitGap", rowUnitGap);
    visit("rowCountSize", rowCountSize);
    visit("rowPointsSize", rowPointsSize);
    visit("dividerY", dividerY);
    visit("scoreY", scoreY);
    visit("killRateY", killRateY);
    visit("totalNumberSize", totalNumberSize);
    visit("smallRankSize", smallRankSize);
    visit("smallRankRightInset", smallRankRightInset);
    visit("totalNumberRightInset", totalNumberRightInset);
    visit("killCountRight", killCountRight);
    visit("totalLabelY", totalLabelY);
    visit("totalRankCenterY", totalRankCenterY);
    visit("bestLeft", bestLeft);
    visit("bestUpdateY", bestUpdateY);
    visit("bestRowY", bestRowY);
    visit("bestDigitGap", bestDigitGap);
    visit("bestDigitSize", bestDigitSize);
    visit("hintLabelY", hintLabelY);
    visit("hintY", hintY);
    visit("choiceY", choiceY);
    visit("choiceGap", choiceGap);
    visit("underlineOffset", underlineOffset);
    visit("underlineHeight", underlineHeight);
    visit("unfocusedAlpha", unfocusedAlpha);
    visit("plateSec", plateSec);
    visit("rowStart", rowStart);
    visit("rowInterval", rowInterval);
    visit("fadeSec", fadeSec);
    visit("rowCountSec", rowCountSec);
    visit("scoreCountSec", scoreCountSec);
    visit("killCountSec", killCountSec);
    visit("stampSec", stampSec);
    visit("stampScale", stampScale);
    visit("totalStampSec", totalStampSec);
    visit("totalStampScale", totalStampScale);
    visit("focusMoveSec", focusMoveSec);
    visit("scoreDelay", scoreDelay);
    visit("killRateDelay", killRateDelay);
    visit("totalDelay", totalDelay);
    visit("bestDelay", bestDelay);
    visit("hintDelay", hintDelay);
    visit("choiceDelay", choiceDelay);
    visit("choiceFadeSec", choiceFadeSec);
  }
};

// リザルトの画面の調整値のファイル
const char *const kConfigPath = "resources/config/ResultConfig.json";
// リザルトの画面の調整値
ResultConfig config;

// 内訳の行が出そろう時刻（4 行）
float RowsEnd() { return config.rowStart + config.rowInterval * kRowLineCount; }
// スコアが出る時刻
float ScoreTime() { return RowsEnd() + config.scoreDelay; }
// 撃墜率が出る時刻
float KillRateTime() { return ScoreTime() + config.scoreCountSec + config.killRateDelay; }
// 総合ランクが出る時刻
float TotalTime() { return KillRateTime() + config.killCountSec + config.totalDelay; }
// ベストが出る時刻
float BestTime() { return TotalTime() + config.bestDelay; }
// ヒントが出る時刻
float HintTime() { return BestTime() + config.hintDelay; }
// 選択肢が出る時刻
float ChoiceTime() { return HintTime() + config.choiceDelay; }

/// <summary>
/// 撃墜率の％（切り捨て。全機撃墜でなければ 100 にならない）
/// </summary>
int KillPercent(int killed, int spawned) {
  return spawned > 0 ? killed * 100 / spawned : 100;
}
} // namespace

void ResultSequence::LoadConfig() { LoadConfigFile(kConfigPath, config); }

void ResultSequence::DrawConfigImGui() { ::DrawConfigImGui(kConfigPath, config); }

ResultSequence::ResultSequence() = default;

ResultSequence::~ResultSequence() = default;

void ResultSequence::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  const Engine::Vector2 kLeftCenter = {0.0f, 0.5f};
  const Engine::Vector2 kCenter = {0.5f, 0.5f};

  plate_.Initialize(spriteRenderer);
  title_ = Engine::Sprite::Create(spriteRenderer, "resources/UI/GameOver/route_title.png", kLeftCenter);
  reclaim_ = Engine::Sprite::Create(spriteRenderer, kDir + "result_reclaim.png", kLeftCenter);
  titleLine_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);

  const char *labels[kRowCount] = {"label_kills", "label_volley",
                                   "label_max_lock", "label_boss"};
  const char *units[kRowCount] = {"unit_kills", nullptr, "unit_times",
                                  nullptr};
  for (int i = 0; i < kRowCount; ++i) {
    rows_[i].label = Engine::Sprite::Create(spriteRenderer, kDir + labels[i] + ".png", kLeftCenter);
    if (units[i]) {
      rows_[i].unit = Engine::Sprite::Create(spriteRenderer, kDir + units[i] + ".png", kLeftCenter);
    }
    rows_[i].count.Initialize(spriteRenderer, DigitText::Style::Pale, kCountMaxChars);
    rows_[i].points.Initialize(spriteRenderer, DigitText::Style::Gold, kNumberMaxChars);
  }
  divider_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);
  scoreLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_score.png", kLeftCenter);
  scoreDigits_.Initialize(spriteRenderer, DigitText::Style::Gold, kNumberMaxChars);
  scoreRank_ = Engine::Sprite::Create(spriteRenderer, GetRankTexturePath(Rank::C), kCenter);
  killRateLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_kill_rate.png", kLeftCenter);
  killCountDigits_.Initialize(spriteRenderer, DigitText::Style::Pale, kNumberMaxChars);
  killRateDigits_.Initialize(spriteRenderer, DigitText::Style::Gold, kCountMaxChars);
  killRateRank_ = Engine::Sprite::Create(spriteRenderer, GetRankTexturePath(Rank::C), kCenter);
  totalLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_total.png", kLeftCenter);
  totalRank_ = Engine::Sprite::Create(spriteRenderer, GetRankTexturePath(Rank::C), kCenter);
  bestUpdate_ = Engine::Sprite::Create(spriteRenderer, kDir + "best_update.png", kLeftCenter);
  bestLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_best.png", kLeftCenter);
  prevLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_prev.png", kLeftCenter);
  bestDigits_.Initialize(spriteRenderer, DigitText::Style::Gold, kNumberMaxChars);
  hintLabel_ = Engine::Sprite::Create(spriteRenderer, kDir + "label_hint.png", kLeftCenter);
  for (size_t i = 0; i < hintSections_.size(); ++i) {
    hintSections_[i] = Engine::Sprite::Create(spriteRenderer, 
        kDir + "hint_section" + std::to_string(i) + ".png", kLeftCenter);
  }
  hintPerfect_ = Engine::Sprite::Create(spriteRenderer, kDir + "hint_perfect.png", kLeftCenter);
  again_ = Engine::Sprite::Create(spriteRenderer, kDir + "choice_again.png", kLeftCenter);
  base_ = Engine::Sprite::Create(spriteRenderer, kDir + "choice_base.png", kLeftCenter);
  underline_ = Engine::Sprite::Create(spriteRenderer, "resources/white1x1.png", kLeftCenter);
}

void ResultSequence::Start(const Result &result) {
  isActive_ = true;
  timer_ = 0.0f;
  result_ = result;
  pendingChoice_ = Choice::None;
  hasChosen_ = false;
  focused_ = Choice::Again;
  focusPos_ = 0.0f;

  const ScoreKeeper::Breakdown &b = result_.breakdown;
  rows_[0].countValue = b.kills;
  rows_[0].pointsValue = b.killPoints;
  rows_[1].countValue = -1;
  rows_[1].pointsValue = b.volleyPoints;
  rows_[2].countValue = b.maxLockCount;
  rows_[2].pointsValue = b.maxLockPoints;
  rows_[3].countValue = -1;
  rows_[3].pointsValue = b.bossPoints;

  scoreRank_->ChangeTexture(GetRankTexturePath(result_.scoreRank));
  killRateRank_->ChangeTexture(GetRankTexturePath(result_.killRateRank));
  totalRank_->ChangeTexture(GetRankTexturePath(result_.overallRank));
  UpdateSprites();
}

void ResultSequence::Update(Engine::Input *input) {
  if (!isActive_) {
    return;
  }
  timer_ += kFrameSec;
  UpdateMenu(input);
  UpdateSprites();
}

ResultSequence::Choice ResultSequence::ConsumeChoice() {
  Choice choice = pendingChoice_;
  pendingChoice_ = Choice::None;
  return choice;
}

float ResultSequence::GetReadySec() const {
  return ChoiceTime() + config.choiceFadeSec;
}

void ResultSequence::UpdateMenu(Engine::Input *input) {
  // 下線を、選んでいる方へ動かす
  const float focusTarget = (focused_ == Choice::Again) ? 0.0f : 1.0f;
  const float focusStep = kFrameSec / config.focusMoveSec;
  focusPos_ += std::clamp(focusTarget - focusPos_, -focusStep, focusStep);

  if (!input || hasChosen_) {
    return;
  }
  // 選択肢が現れきる前に決定を押すと、現れきった所まで飛ばす（その押下では選ばない）
  if (timer_ < GetReadySec()) {
    if (MenuInput::IsDecideTriggered(input)) {
      timer_ = GetReadySec();
    }
    return;
  }
  if (MenuInput::IsLeftTriggered(input) || MenuInput::IsRightTriggered(input) ||
      MenuInput::IsUpTriggered(input) || MenuInput::IsDownTriggered(input)) {
    focused_ = (focused_ == Choice::Again) ? Choice::Base : Choice::Again;
  }
  if (MenuInput::IsDecideTriggered(input)) {
    pendingChoice_ = focused_;
    hasChosen_ = true;
  }
}

void ResultSequence::UpdateSprites() {
  const float t = timer_;

  //---- 1. 板と空域名 ----
  const float plateIn = Engine::EaseOutCubic(Engine::Progress(t, 0.0f, config.plateSec));
  const float slide = config.plateSlide * (1.0f - plateIn);
  plate_.Set(config.plateLeft + slide, config.plateTop, config.plateBottom, plateIn);
  UiText::Place(*title_, config.contentLeft + slide, config.titleY, kTitlePad, plateIn);
  UiText::Place(*reclaim_,
            config.contentLeft + slide + UiText::InkWidth(*title_, kTitlePad) + config.reclaimGap,
            config.titleY, kTextPad, plateIn);
  titleLine_->SetPosition({config.contentLeft + slide, config.titleLineY});
  titleLine_->SetSize({config.contentRight - config.contentLeft, config.lineHeight});
  titleLine_->SetColor({UiColor::kGold[0], UiColor::kGold[1],
                        UiColor::kGold[2], config.lineAlpha * plateIn});
  titleLine_->Update(kUvTransform);

  //---- 2. 内訳を上から 1 行ずつ数え上げる ----
  for (int i = 0; i < kRowCount; ++i) {
    Row &row = rows_[i];
    const float start = config.rowStart + config.rowInterval * static_cast<float>(i);
    const float alpha = Engine::EaseOutCubic(Engine::Progress(t, start, config.fadeSec));
    const float count = Engine::EaseOutCubic(Engine::Progress(t, start, config.rowCountSec));
    const float y = config.rowTop + config.rowStep * static_cast<float>(i);
    UiText::Place(*row.label, config.contentLeft, y, kTextPad, alpha);
    if (row.countValue >= 0) {
      const std::string countText = std::to_string(row.countValue);
      row.count.Set(countText, {config.rowCountRight, y}, config.rowCountSize, 1.0f,
                    {1.0f, 1.0f, 1.0f, alpha});
      if (row.unit) {
        UiText::Place(*row.unit, config.rowCountRight + config.rowUnitGap, y, kTextPad, alpha);
      }
    }
    const int points =
        static_cast<int>(static_cast<float>(row.pointsValue) * count);
    row.points.Set(DigitText::FormatNumber(points), {config.contentRight, y},
                   config.rowPointsSize, 1.0f, {1.0f, 1.0f, 1.0f, alpha});
  }

  //---- 3. 細い線 ----
  const float dividerAlpha = Engine::Progress(t, RowsEnd(), config.fadeSec);
  divider_->SetPosition({config.contentLeft, config.dividerY});
  divider_->SetSize({config.contentRight - config.contentLeft, config.lineHeight});
  divider_->SetColor({UiColor::kGold[0], UiColor::kGold[1], UiColor::kGold[2],
                      config.lineAlpha * dividerAlpha});
  divider_->Update(kUvTransform);

  // ランクの文字: 数え上げが終わった瞬間に大きく出て、落ち着く
  auto placeRank = [](Engine::Sprite &sprite, Engine::Vector2 center, float size,
                      float time, float stampSec, float stampScale) {
    const float appear = Engine::Progress(time, 0.0f, config.fadeSec);
    const float stamp =
        1.0f + stampScale * (1.0f - Engine::EaseOutCubic(Engine::Progress(time, 0.0f, stampSec)));
    const float scale = size / kRankImageSize * stamp;
    sprite.SetPosition(center);
    sprite.SetScale({scale, scale});
    sprite.SetColor({1.0f, 1.0f, 1.0f, time >= 0.0f ? appear : 0.0f});
    sprite.Update(kUvTransform);
  };

  //---- 4. スコアと撃墜率 ----
  const int total = result_.breakdown.GetTotal();
  const float scoreAlpha = Engine::Progress(t, ScoreTime(), config.fadeSec);
  const float scoreCount = Engine::EaseOutCubic(Engine::Progress(t, ScoreTime(), config.scoreCountSec));
  UiText::Place(*scoreLabel_, config.contentLeft, config.scoreY, kTextPad, scoreAlpha);
  scoreDigits_.Set(
      DigitText::FormatNumber(static_cast<int>(static_cast<float>(total) * scoreCount)),
      {(config.contentRight - config.totalNumberRightInset), config.scoreY}, config.totalNumberSize, 1.0f,
      {1.0f, 1.0f, 1.0f, scoreAlpha});
  placeRank(*scoreRank_, {(config.contentRight - config.smallRankRightInset), config.scoreY}, config.smallRankSize,
            t - (ScoreTime() + config.scoreCountSec), config.stampSec, config.stampScale);

  const int killed = result_.breakdown.kills;
  const int spawned = result_.spawned;
  const float killAlpha = Engine::Progress(t, KillRateTime(), config.fadeSec);
  const float killCount = Engine::EaseOutCubic(Engine::Progress(t, KillRateTime(), config.killCountSec));
  UiText::Place(*killRateLabel_, config.contentLeft, config.killRateY, kTextPad, killAlpha);
  killCountDigits_.Set(std::to_string(killed) + " / " + std::to_string(spawned),
                       {config.killCountRight, config.killRateY}, config.rowCountSize, 1.0f,
                       {1.0f, 1.0f, 1.0f, killAlpha});
  const int percent = static_cast<int>(
      static_cast<float>(KillPercent(killed, spawned)) * killCount);
  killRateDigits_.Set(std::to_string(percent) + "%",
                      {(config.contentRight - config.totalNumberRightInset), config.killRateY}, config.totalNumberSize, 1.0f,
                      {1.0f, 1.0f, 1.0f, killAlpha});
  placeRank(*killRateRank_, {(config.contentRight - config.smallRankRightInset), config.killRateY}, config.smallRankSize,
            t - (KillRateTime() + config.killCountSec), config.stampSec, config.stampScale);

  //---- 5. 総合ランクとベスト ----
  const float totalAlpha = Engine::Progress(t, TotalTime(), config.fadeSec);
  UiText::Place(*totalLabel_, config.contentLeft, config.totalLabelY, kTextPad, totalAlpha);
  const float totalInk = UiText::InkWidth(*totalRank_, kRankPad);
  placeRank(*totalRank_, {config.contentLeft + totalInk * 0.5f, config.totalRankCenterY},
            kRankImageSize, t - TotalTime(), config.totalStampSec, config.totalStampScale);

  const float bestAlpha = Engine::Progress(t, BestTime(), config.fadeSec);
  const Engine::Vector4 bestColor = {1.0f, 1.0f, 1.0f, bestAlpha};
  // 更新したら「ベスト更新」と前のベスト、しなければ今のベスト
  Engine::Sprite &rowLabel = result_.isNewBest ? *prevLabel_ : *bestLabel_;
  const bool isRowShown = !result_.isNewBest || result_.hasPreviousBest;
  const int rowValue =
      result_.isNewBest ? result_.previousBestScore : result_.bestScore;
  UiText::Place(*bestUpdate_, config.bestLeft, config.bestUpdateY, kTextPad, bestAlpha);
  UiText::Place(rowLabel, config.bestLeft, config.bestRowY, kTextPad,
            isRowShown ? bestAlpha : 0.0f);
  bestDigits_.Set(DigitText::FormatNumber(rowValue),
                  {config.bestLeft + UiText::InkWidth(rowLabel, kTextPad) + config.bestDigitGap,
                   config.bestRowY},
                  config.bestDigitSize, 0.0f,
                  isRowShown ? bestColor : Engine::Vector4{0.0f, 0.0f, 0.0f, 0.0f});

  //---- 6. ヒント ----
  const float hintAlpha = Engine::Progress(t, HintTime(), config.fadeSec);
  UiText::Place(*hintLabel_, config.contentLeft, config.hintLabelY, kTextPad, hintAlpha);
  for (auto &section : hintSections_) {
    UiText::Place(*section, config.contentLeft, config.hintY, kTextPad, hintAlpha);
  }
  UiText::Place(*hintPerfect_, config.contentLeft, config.hintY, kTextPad, hintAlpha);

  //---- 7. 選択肢 ----
  const float choiceAlpha = Engine::EaseOutCubic(Engine::Progress(t, ChoiceTime(), config.choiceFadeSec));
  const float againFocus = 1.0f - focusPos_;
  const float baseFocus = focusPos_;
  const float againWidth = UiText::InkWidth(*again_, kChoicePad);
  const float baseWidth = UiText::InkWidth(*base_, kChoicePad);
  const float baseLeft = config.contentLeft + againWidth + config.choiceGap;
  UiText::Place(*again_, config.contentLeft, config.choiceY, kChoicePad,
            Engine::Lerp(config.unfocusedAlpha, 1.0f, againFocus) * choiceAlpha);
  UiText::Place(*base_, baseLeft, config.choiceY, kChoicePad,
            Engine::Lerp(config.unfocusedAlpha, 1.0f, baseFocus) * choiceAlpha);
  const float eased = Engine::EaseInOutCubic(focusPos_);
  underline_->SetPosition(
      {Engine::Lerp(config.contentLeft, baseLeft, eased), config.choiceY + config.underlineOffset});
  underline_->SetSize({Engine::Lerp(againWidth, baseWidth, eased), config.underlineHeight});
  underline_->SetColor({UiColor::kGold[0], UiColor::kGold[1],
                        UiColor::kGold[2], choiceAlpha});
  underline_->Update(kUvTransform);
}

void ResultSequence::Draw() {
  if (!isActive_) {
    return;
  }
  const float t = timer_;
  plate_.Draw();
  title_->Draw();
  reclaim_->Draw();
  titleLine_->Draw();
  for (int i = 0; i < kRowCount; ++i) {
    if (t < config.rowStart + config.rowInterval * static_cast<float>(i)) {
      continue;
    }
    Row &row = rows_[i];
    row.label->Draw();
    if (row.countValue >= 0) {
      row.count.Draw();
      if (row.unit) {
        row.unit->Draw();
      }
    }
    row.points.Draw();
  }
  if (t >= RowsEnd()) {
    divider_->Draw();
  }
  if (t >= ScoreTime()) {
    scoreLabel_->Draw();
    scoreDigits_.Draw();
  }
  if (t >= ScoreTime() + config.scoreCountSec) {
    scoreRank_->Draw();
  }
  if (t >= KillRateTime()) {
    killRateLabel_->Draw();
    killCountDigits_.Draw();
    killRateDigits_.Draw();
  }
  if (t >= KillRateTime() + config.killCountSec) {
    killRateRank_->Draw();
  }
  if (t >= TotalTime()) {
    totalLabel_->Draw();
    totalRank_->Draw();
  }
  if (t >= BestTime()) {
    if (result_.isNewBest) {
      bestUpdate_->Draw();
      if (result_.hasPreviousBest) {
        prevLabel_->Draw();
        bestDigits_.Draw();
      }
    } else {
      bestLabel_->Draw();
      bestDigits_.Draw();
    }
  }
  if (t >= HintTime()) {
    hintLabel_->Draw();
    if (result_.hintSection < 0) {
      hintPerfect_->Draw();
    } else {
      const int index = (std::min)(result_.hintSection,
                                   static_cast<int>(hintSections_.size()) - 1);
      hintSections_[index]->Draw();
    }
  }
  if (t >= ChoiceTime()) {
    underline_->Draw();
    again_->Draw();
    base_->Draw();
  }
}
