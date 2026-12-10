#pragma once

namespace Engine {

// エンジン・ゲーム共通の固定フレームレート時間定数
inline constexpr float kFixedFps = 60.0f;
inline constexpr float kFixedDeltaTime = 1.0f / kFixedFps;

} // namespace Engine