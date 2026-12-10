#pragma once
// Windows.h の min / max マクロが std::min / std::max を壊さないようにする
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <cstdint>

#pragma comment(lib, "winmm.lib")

namespace Engine {

class WindowSystem {

private:
  HWND hwnd_ = nullptr;

  WNDCLASS wc_{};

public:
  // 静的メンバ関数
  static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam,
                                     LPARAM lparam);
  // クライアント領域のサイズ 静的
  static const int32_t kClientWidth = 1280;
  static const int32_t kClientHeight = 720;
  static constexpr float kClientWidthF = static_cast<float>(kClientWidth);
  static constexpr float kClientHeightF = static_cast<float>(kClientHeight);
  static constexpr float kClientCenterX = kClientWidthF * 0.5f;
  static constexpr float kClientCenterY = kClientHeightF * 0.5f;
  static constexpr float kClientAspectRatio = kClientWidthF / kClientHeightF;

public:
  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize();

  /// <summary>
  /// 更新
  /// </summary>
  void Update();

  /// <summary>
  /// 終了
  /// </summary>
  void Finalize();

  /// <summary>
  /// hwndゲッター
  /// </summary>
  /// <returns></returns>
  HWND GetHwnd() const { return hwnd_; }

  /// <summary>
  /// hInstanceゲッター
  /// </summary>
  /// <returns></returns>
  HINSTANCE GetHInstance() const { return wc_.hInstance; }

  /// <summary>
  /// メッセージ処理
  /// </summary>
  /// <returns></returns>
  bool ProcessMessage();
};

} // namespace Engine