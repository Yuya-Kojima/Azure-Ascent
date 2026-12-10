#pragma once
#include "Actor/Boss.h"
#include "Math/Vector2.h"
#include <string>
#include <vector>

class RailCamera;

/// <summary>
/// ボスの出来事に合わせて、カメラを揺らし、形態変化の間はボスへ寄せて戻す
/// 形態変化が始まったら画角を狭めながらボスを注視し、終わったら少し保ってから画角と注視を戻す
/// </summary>
class BossCameraDirector {
public:
  /// <summary>
  /// ボスのカメラの調整値（resources/config/BossCameraConfig.json）
  /// </summary>
  struct Config {
    float zoomFovDegrees = 25.0f;           // 寄ったときの画角（度）
    float zoomInSeconds = 1.0f;             // 寄り切るまでの秒数
    float holdSeconds = 1.0f;               // 形態変化の後、寄ったまま保つ秒数
    float pullBackSeconds = 1.0f;           // 保った後、戻し切るまでの秒数
    float zoomInShakeMaxIntensity = 0.5f;   // 寄る間の揺れの強さ（形態変化の進み 0〜1 に掛ける）
    float zoomInShakeSeconds = 0.1f;        // 寄る間の揺れの秒数
    // 出来事ごとの揺れ（x が強さ、y が秒数）
    Engine::Vector2 counterShake = {1.5f, 0.5f};    // カウンター成功
    Engine::Vector2 barrageShake = {0.3f, 0.1f};    // 弾をばらまいた
    Engine::Vector2 missileShake = {0.5f, 0.15f};   // ミサイルを出した
    Engine::Vector2 dashShake = {0.8f, 0.3f};       // 突進を始めた
    Engine::Vector2 transitionShake = {3.0f, 0.5f}; // 形態変化が終わった

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("zoomFovDegrees", zoomFovDegrees);
      visit("zoomInSeconds", zoomInSeconds);
      visit("holdSeconds", holdSeconds);
      visit("pullBackSeconds", pullBackSeconds);
      visit("zoomInShakeMaxIntensity", zoomInShakeMaxIntensity);
      visit("zoomInShakeSeconds", zoomInShakeSeconds);
      visit("counterShake", counterShake);
      visit("barrageShake", barrageShake);
      visit("missileShake", missileShake);
      visit("dashShake", dashShake);
      visit("transitionShake", transitionShake);
    }
  };

  /// <summary>
  /// 調整値をファイルから読む
  /// </summary>
  static void LoadConfig();

  /// <summary>
  /// 調整値の ImGui（保存・読み直しのボタンつき）
  /// </summary>
  static void DrawConfigImGui();

  /// <summary>
  /// ボスの出来事 1 つを受けて、カメラを揺らし、寄る・戻す流れを始める
  /// </summary>
  void OnEvent(Boss::CameraEvent event, RailCamera &railCamera);

  /// <summary>
  /// 寄る・戻す流れを 1 フレーム進めて、画角と注視をカメラへ渡す
  /// ボスがいなくなったら（boss が nullptr）、画角と注視をすぐ戻して流れを終える
  /// </summary>
  void Update(const Boss *boss, RailCamera &railCamera);

  /// <summary>
  /// 流れを止めて、何もしていない状態に戻す（カメラには触らない）
  /// </summary>
  void Reset();

private:
  // 寄る・戻す流れ
  enum class Flow {
    None,     // 何もしていない
    ZoomIn,   // 形態変化の間、ボスへ寄せる
    PullBack, // 形態変化の後、保ってから戻す
  };

  // 画角と注視を初期値へ戻して流れを終える
  void Finish(RailCamera &railCamera);

  Flow flow_ = Flow::None;
  float flowTimer_ = 0.0f; // 今の流れが始まってからの秒数

  static Config config_; // 調整値
};
