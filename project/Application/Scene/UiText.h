#pragma once
#include "Math/Transform.h"
#include "Render/Sprite/Sprite.h"

// 文字の画像（縁に余白 pad を持つ）を置くための関数
namespace UiText {

/// <summary>
/// 文字の画像を、縁の余白を除いた文字の左端 inkLeft・縦の中心 centerY に、大きさ scale 倍・不透明度 alpha で置く
/// </summary>
inline void Place(Engine::Sprite &sprite, float inkLeft, float centerY, float pad,
                  float alpha, float scale = 1.0f) {
  // UV は画像全体をそのまま使う
  const Engine::Transform uvTransform = {
      {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
  sprite.SetPosition({inkLeft - pad * scale, centerY});
  sprite.SetScale({scale, scale});
  sprite.SetColor({1.0f, 1.0f, 1.0f, alpha});
  sprite.Update(uvTransform);
}

/// <summary>
/// 縁の余白を除いた文字の幅
/// </summary>
inline float InkWidth(const Engine::Sprite &sprite, float pad) {
  return sprite.GetSize().x - pad * 2.0f;
}

} // namespace UiText
