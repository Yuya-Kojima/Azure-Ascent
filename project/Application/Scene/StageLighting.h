#pragma once
#include "Math/Vector3.h"

namespace Engine { class Skybox; }
namespace Engine { class Object3dRenderer; }
namespace Engine { class PostProcess; }
namespace Engine { struct CloudSeaClearing; }

/// <summary>
/// ステージの空・光・霧・ポストエフェクトの値を持ち、毎フレーム描画側へ設定する。
/// 値は resources/config/StageLightingConfig.json に保存し、ImGui から調整する
/// </summary>
class StageLighting {
public:
  // 画面の色は「線形の値 × 露出 → ACES トーンマップ → sRGB」で決まる
  struct Config {
    // 空（手続き生成）
    Engine::Vector3 skyZenith = {0.025f, 0.025f, 0.035f};    // 天頂の色
    Engine::Vector3 skyHorizon = {0.072f, 0.080f, 0.103f};   // 地平線の色
    Engine::Vector3 sunDir = {0.1f, -0.02f, 1.0f};           // 太陽の方向（y<0 で地平線の下に隠れる）
    Engine::Vector3 sunColor = {1.0f, 0.5f, 0.22f};          // 太陽の色
    float sunIntensity = 0.5f;                       // 太陽の本体と周りのにじみ、雲が太陽の色を受ける強さ
    float horizonGlow = 4.0f;                        // 地平線の光の強さ（太陽の色に掛ける）
    float horizonGlowHeight = 0.03f;                 // 地平線の光の帯の高さ（方向ベクトルの y）
    float horizonGlowAzimuth = 6.0f;                 // 地平線の光の方位の絞り（大きいほど太陽の左右だけ）
    float cloudAmount = 0.75f;                       // 雲の量（0〜1）
    Engine::Vector3 cloudColor = {0.025f, 0.026f, 0.034f};   // 雲のふたの色
    float cloudOpacity = 0.95f;                      // 雲の不透明度
    float cloudRim = 0.1f;                           // 太陽側で雲の縁が光る強さ

    // 平行光源と環境光
    Engine::Vector3 lightFrom = {0.5f, 0.65f, -0.55f};       // 光が来る方向（物体から光源へ向かう向き）
    Engine::Vector3 lightColor = {0.85f, 0.95f, 1.1f};       // 光の色
    float lightIntensity = 0.75f;                    // 光の強さ
    Engine::Vector3 skyAmbient = {0.35f, 0.40f, 0.50f};      // 上を向いた面が受ける環境光
    Engine::Vector3 groundAmbient = {0.18f, 0.20f, 0.25f};   // 下を向いた面が受ける環境光
    Engine::Vector3 backRimFrom = {0.1f, 0.05f, 1.0f};       // 逆光の縁を作る光が来る方向
    Engine::Vector3 backRimColor = {1.2f, 0.62f, 0.25f};     // 逆光の縁の色
    float backRimIntensity = 0.0f;                   // 逆光の縁の強さ（0で無効）
    float backRimPower = 4.0f;                       // 逆光の縁の鋭さ（大きいほど細い）

    // 霧（地平線の色に溶かす）
    float fogNear = 120.0f;                          // 霧がかかり始める距離
    float fogFar = 700.0f;                           // 地平線の色になりきる距離

    // ポストエフェクト
    float exposure = 0.6f;                           // 露出
    bool useBloom = true;                            // ブルームを使うか
    float bloomThreshold = 1.0f;                     // にじませる明るさ（露出前の輝度）
    float bloomIntensity = 0.4f;                     // にじみの強さ
    float bloomSigma = 4.0f;                         // にじみの広さ
    bool useVignette = true;                         // 周辺を暗くするか
    float vignetteScale = 16.0f;                     // 周辺減光の範囲（大きいほど暗い所が狭い）
    float vignetteExponent = 0.5f;                   // 周辺減光の境目の強さ
  };

  // 晴れの円の境目の見た目（角度は度）
  struct ClearEdge {
    float softnessDeg = 8.0f;    // 境目のぼかしの幅
    float darkWidthDeg = 25.0f;  // 境目の外側で闇が濃くなる帯の幅
    float darkStrength = 0.5f;   // 闇が濃くなる強さ（0〜1）
    float noiseDeg = 6.0f;       // 境目を雲のノイズで内外へ揺らす幅
  };

  // 晴れの進み具合（クリア演出が毎フレーム渡す）
  struct ClearState {
    Engine::Vector3 center = {0.0f, 1.0f, 0.0f}; // 晴れの円の中心の向き（ワールド）
    float radius = 0.0f;                 // 晴れの円の半径（中心からの角度、ラジアン。0 で晴れなし）
    float amount = 0.0f;                 // 光・霧・ポストエフェクトを晴れの値へ寄せる割合（0〜1）
    float edgeDarkScale = 1.0f;          // 境目の闇の濃さに掛ける値（0〜1）
    float sunIntensityScale = 1.0f;      // 晴れた空の太陽の強さに掛ける値
    bool hasSunDirection = false;        // 晴れた空の太陽の向きを、下の向きに置き換えるか（物を照らす光と逆光の縁も、晴れの割合だけこの向きへ寄せる）
    Engine::Vector3 sunDirection = {0.0f, 1.0f, 0.0f}; // 晴れた空の太陽の向き（ワールド）
  };

  /// <summary>
  /// 設定ファイルを読み込む（ないときは既定値のまま）
  /// </summary>
  void Initialize();

  /// <summary>
  /// 晴れの進み具合を決める（Apply の前に呼ぶ）
  /// </summary>
  void SetClearState(const ClearState &state) { clearState_ = state; }

  /// <summary>
  /// 光・霧・ポストエフェクトを晴れの値へ寄せている割合（0〜1）
  /// </summary>
  float GetClearAmount() const;

  /// <summary>
  /// 晴れた空を全体に混ぜて見る割合（0〜1。ImGui で調べるとき。雲海の円の外側の色を合わせるのに使う）
  /// </summary>
  float GetClearPreview() const { return clearPreview_; }

  /// <summary>
  /// 雲海へ渡す晴れの円（空と同じ円と、円の内外の霧の色）を out に書く。skyTime は空の時刻（秒）
  /// </summary>
  void FillCloudSeaClearing(Engine::CloudSeaClearing &out, float skyTime) const;

  /// <summary>
  /// 空・光・霧・ポストエフェクトを設定する
  /// </summary>
  void Apply(Engine::Skybox *skybox, Engine::Object3dRenderer *renderer,
             Engine::PostProcess *postProcess, float skyTime) const;

  /// <summary>
  /// 全シーン共通の光から、足した環境光と逆光の縁を外す
  /// </summary>
  static void ResetSharedLight(Engine::Object3dRenderer *renderer);

  /// <summary>
  /// 調整用の ImGui（呼び出し側の窓の中に描く）
  /// </summary>
  void DrawImGui();

private:
  void LoadConfig();
  void SaveConfig() const;

  Config config_;      // 淀んだ空（ふだん）の値
  Config clearConfig_; // 晴れた空の値
  ClearEdge clearEdge_;
  ClearState clearState_;
  // 晴れた空を全体に混ぜて見る割合（ImGui で晴れの値を調べる。保存しない）
  float clearPreview_ = 0.0f;
};
