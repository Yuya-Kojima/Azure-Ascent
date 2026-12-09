#pragma once

/// <summary>
/// ボスの調整値（resources/config/BossConfig.json）
/// HP・形態変化・突進のあとの隙・装甲の HP
/// </summary>
class BossConfig {
public:
  /// <summary>
  /// ファイルから読む（ファイルにない値は今の値のまま）
  /// </summary>
  void Load();

  /// <summary>
  /// ファイルへ書き出す
  /// </summary>
  void Save() const;

  /// <summary>
  /// 調整値の ImGui
  /// </summary>
  void DrawImGui();

  int maxHp = 500;                  // ボスの最大 HP
  float phase2HpRatio = 0.7f;       // HP がこの割合まで減ったら形態変化する（0〜1）
  float transitionSeconds = 3.5f;   // 形態変化にかける秒数
  float dashCooldownSeconds = 1.5f; // 突進のあとに隙を晒す秒数
  int dashCooldownTurns = 3;        // 突進のあと、突進を候補に戻すまでの攻撃の回数
  int bitHp = 30;                   // 装甲 1 枚の HP
};
