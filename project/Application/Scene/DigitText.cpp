#include "DigitText.h"
#include "../../externals/nlohmann/json.hpp"
#include "Math/MathUtil.h"
#include "Sprite/Sprite.h"
#include <array>
#include <fstream>

namespace {
// UV は切り出した範囲をそのまま使う
const Engine::Transform kUvTransform = {
    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
// 空白の幅（数字 1 文字の送り幅に対する割合）
const float kSpaceAdvanceRate = 0.5f;
constexpr float kDefaultGlyphBaseSize = 64.0f; // .json に大きさがないときの、画像に描いた文字の大きさ（px）
constexpr int kGlyphTableSize = 128; // 文字の表の大きさ（ASCII の文字数）
constexpr int kDigitGroupSize = 3; // 桁区切りのカンマを入れる桁数（桁）

// 数字の色ごとの画像の名前（resources/UI/Score/ の .png と .json）。DigitText::Style の並びと同じ
constexpr std::array<const char *, 3> kStyleNames = {
    "digits_gold", // Gold
    "digits_glow", // Glow
    "digits_pale", // Pale
};
} // namespace

DigitText::DigitText() = default;

DigitText::~DigitText() = default;

void DigitText::Initialize(Engine::SpriteRenderer *spriteRenderer, Style style,
                           size_t maxChars) {
  const std::string base =
      std::string("resources/UI/Score/") + kStyleNames[static_cast<size_t>(style)];
  texturePath_ = base + ".png";

  // 文字ごとの位置を読む
  std::ifstream file(base + ".json");
  if (file.is_open()) {
    nlohmann::json root;
    try {
      file >> root;
      baseSize_ = root.value("size", kDefaultGlyphBaseSize);
      pad_ = root.value("pad", 0.0f);
      height_ = root.value("height", 0.0f);
      for (auto &[key, value] : root["glyphs"].items()) {
        if (key.size() != 1) {
          continue;
        }
        const unsigned char ch = static_cast<unsigned char>(key[0]);
        if (ch >= kGlyphTableSize) {
          continue;
        }
        glyphs_[ch] = {value.value("x", 0.0f), value.value("width", 0.0f),
                       value.value("advance", 0.0f)};
        hasGlyph_[ch] = true;
      }
    } catch (const nlohmann::json::exception &) {
    }
  }

  sprites_.clear();
  for (size_t i = 0; i < maxChars; ++i) {
    auto sprite = std::make_unique<Engine::Sprite>();
    sprite->Initialize(spriteRenderer, texturePath_);
    sprite->SetAnchorPoint({0.0f, 0.5f});
    sprites_.push_back(std::move(sprite));
  }
  usedCount_ = 0;
}

const DigitText::Glyph *DigitText::FindGlyph(char ch) const {
  const unsigned char index = static_cast<unsigned char>(ch);
  if (index >= kGlyphTableSize || !hasGlyph_[index]) {
    return nullptr;
  }
  return &glyphs_[index];
}

float DigitText::GetWidth(const std::string &text, float size) const {
  const float scale = size / baseSize_;
  const Glyph *zero = FindGlyph('0');
  float width = 0.0f;
  for (char ch : text) {
    if (const Glyph *glyph = FindGlyph(ch)) {
      width += glyph->advance;
    } else if (ch == ' ' && zero) {
      width += zero->advance * kSpaceAdvanceRate;
    }
  }
  return width * scale;
}

void DigitText::Set(const std::string &text, Engine::Vector2 pos, float size,
                    float alignX, const Engine::Vector4 &color) {
  const float scale = size / baseSize_;
  const Glyph *zero = FindGlyph('0');
  float penX = pos.x - GetWidth(text, size) * alignX;
  usedCount_ = 0;
  for (char ch : text) {
    const Glyph *glyph = FindGlyph(ch);
    if (!glyph) {
      if (ch == ' ' && zero) {
        penX += zero->advance * kSpaceAdvanceRate * scale;
      }
      continue;
    }
    if (usedCount_ >= sprites_.size()) {
      break;
    }
    // 文字の形（縁の余白を除いた幅）を送り幅の真ん中に置く
    const float inkWidth = glyph->width - pad_ * 2.0f;
    const float left = penX + ((glyph->advance - inkWidth) * 0.5f - pad_) * scale;
    Engine::Sprite &sprite = *sprites_[usedCount_++];
    sprite.SetTextureLeftTop({glyph->x, 0.0f});
    sprite.SetTextureSize({glyph->width, height_});
    sprite.SetSize({glyph->width * scale, height_ * scale});
    sprite.SetPosition({left, pos.y});
    sprite.SetColor(color);
    sprite.Update(kUvTransform);
    penX += glyph->advance * scale;
  }
}

void DigitText::Draw() {
  for (size_t i = 0; i < usedCount_; ++i) {
    sprites_[i]->Draw();
  }
}

std::string DigitText::FormatNumber(int value) {
  const bool isNegative = value < 0;
  std::string digits = std::to_string(isNegative ? -value : value);
  std::string result;
  const int length = static_cast<int>(digits.size());
  for (int i = 0; i < length; ++i) {
    result += digits[i];
    const int remain = length - 1 - i;
    if (remain > 0 && remain % kDigitGroupSize == 0) {
      result += ',';
    }
  }
  return isNegative ? "-" + result : result;
}
