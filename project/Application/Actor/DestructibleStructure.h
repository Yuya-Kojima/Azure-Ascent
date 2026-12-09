#pragma once
#include "Actor/EnemyPart.h"
#include "Effect/BondGraph.h"
#include "Effect/CollapseSimulation.h"
#include "Math/Matrix4x4.h"
#include "Math/Vector3.h"
#include <memory>
#include <string>
#include <vector>

class FracturePieceSet;
class LineRenderer;
class Object3d;
class Object3dRenderer;

/// <summary>
/// 壊せる建物。配置物の 1 つを置き場所にして立ち、芯を全部壊されると崩れる
/// 見た目は自分の箱で描き、立っている間は箱がロックの陰になる
/// 状態は 立つ → 崩れる → 終わり の順に移る
/// 読み込み時に箱を割った破片どうしのつながり（BondGraph）を作り、崩れるときは崩れの計算（CollapseSimulation）に渡して、破片を 1 つずつ描く
/// 値は resources/config/StructureConfig.json から読む
/// 置き場所の配置物はエディタで動かすためだけに使い、描かず、陰にも数えない
/// </summary>
class DestructibleStructure : public IEnemyPartOwner {
public:
  // 箱 1 個（建物の中の中心・半分の大きさ m）。建物の中の座標は x 右・y 上・z 前、原点は根元の中心
  struct Box {
    Vector3 center;
    Vector3 halfSize;
  };

  // 建物の形（箱の組み合わせと芯）
  struct Shape {
    std::vector<Box> boxes;
    std::vector<EnemyPart::Spec> cores;
  };

  // 調整値
  struct Config {
    int chunkSeedCount = 12;       // 箱 1 個を割る数（≒ 破片の数）
    float density = 2400.0f;       // 破片の密度（kg/m³。コンクリートと同じ）
    float gravityScale = 3.0f;     // 崩れの重力の倍率（1 で本当の重力）
    float coreBreakRadius = 10.0f; // 芯が全部壊れたとき、重心が芯からこの距離（m）以内の破片はつながりを全部切る
    float tensionLimit = 2.5f;     // つながりの引っ張りの限界（MPa）
    float compressionLimit = 30.0f; // つながりの押しつぶしの限界（MPa）
    float shearLimit = 3.0f;       // つながりのずれの限界（MPa）
    float chunkLifetime = 6.0f;    // 崩れ始めてから、動いている破片を描く秒数
  };

  DestructibleStructure();
  ~DestructibleStructure() override;

  /// <summary>
  /// 名前の形があるか
  /// </summary>
  static bool HasShape(const std::string &shapeName);

  /// <summary>
  /// 初期化
  /// </summary>
  /// <param name="renderer">箱を描く描画係</param>
  /// <param name="anchor">置き場所の配置物（シーンが持つ。建物より長生きすること）</param>
  /// <param name="shapeName">形の名前（HasShape で確かめてから渡す）</param>
  void Initialize(Object3dRenderer *renderer, const Object3d *anchor, const std::string &shapeName);

  /// <summary>
  /// 状態を 1 フレーム進め、行列を作り直す（ワールドが動いているフレームに呼ぶ）
  /// </summary>
  void Update();

  /// <summary>
  /// 状態は進めず、置き場所の位置と向きから建物と箱の行列だけを作り直す（エディタ・ヒットストップ中）
  /// </summary>
  void UpdateTransform();

  void Draw();

  /// <summary>
  /// ロックの陰にする箱を足す（ワールド → 箱の中の座標で箱が -1〜1 になる行列）。立っている間だけ足す
  /// </summary>
  void AppendOccluders(std::vector<Matrix4x4> &worldToBoxes) const;

  /// <summary>
  /// つながりをデバッグの線で描く。立っている間は 破片の重心 → 面の中心 → 相手の重心、崩れ始めたら切れていないつながりを 破片 → 相手 で描く
  /// 色: 箱の中 水色 / 箱どうし 黄 / 根元 緑
  /// </summary>
  void DrawDebugBonds(LineRenderer &lines) const;

  /// <summary>
  /// 調整値と、崩れの計算の様子（数・負担・時間）を ImGui に出す
  /// </summary>
  void DrawImGui();

  const Object3d *GetAnchor() const { return anchor_; }
  const std::string &GetShapeName() const { return shapeName_; }

  // IEnemyPartOwner
  int GetPartCount() const override { return static_cast<int>(shape_->cores.size()); }
  EnemyPart::Spec GetPartSpec(int index) const override { return shape_->cores[index]; }
  void SetPart(int index, EnemyPart *part) override;
  const Matrix4x4 &GetPartFrame(int) const override { return frame_; }
  Vector3 GetPartRotation(int) const override;
  bool CanPartFire() const override { return false; }
  void OnPartDestroyed(int index) override;

private:
  class State;           // 基底
  class StandingState;   // 立っている。芯が全部壊れたら崩れるへ
  class CollapsingState; // 崩れの計算を進める。描く秒数が過ぎたら終わりへ
  class FinishedState;   // 動かない破片だけが残る

  // 破片 1 つを描く物
  struct PieceView {
    std::unique_ptr<Object3d> outer; // 外側の面
    std::unique_ptr<Object3d> cap;   // 割れ口の面（なければ nullptr）
  };

  void ChangeState(std::unique_ptr<State> next);

  /// <summary>
  /// 箱を割った破片から、つながりのグラフを作る（建物の中の座標）
  /// 箱の中: 割るときに記録した共有する面 / 箱どうし: 境目の面で重なる外側の面 / 根元: 一番下の面に乗る外側の面
  /// </summary>
  void BuildBondGraph(const FracturePieceSet &pieceSet);

  /// <summary>
  /// 崩れの計算を始め、負担を立っている状態に近づけてから、芯の周りの破片のつながりを切る。破片を描く物を作る（崩れるに入るときに呼ぶ）
  /// </summary>
  void BeginCollapse();

  /// <summary>
  /// 崩れの計算を 1 フレーム進め、破片を描く物を動かす
  /// </summary>
  /// <returns>動いている破片を描く秒数が過ぎたら true</returns>
  bool UpdateCollapse();

  /// <summary>
  /// 調整値から、崩れの計算の 1 ステップの決まりを作る
  /// </summary>
  CollapseSimulation::StepSettings MakeStepSettings() const;

  /// <summary>
  /// 破片・つながり・芯・設定値を一時フォルダのテキストに書き出す
  /// </summary>
  void ExportBondGraph() const;

  /// <summary>
  /// 崩れの計算から破片の位置と向きを読み、描く物に渡す
  /// </summary>
  void UpdatePieceViews();

  /// <summary>
  /// 設定ファイルから調整値を読む（ファイルがなければ既定値のまま）
  /// </summary>
  static void LoadConfig(Config &config);

  /// <summary>
  /// 調整値を設定ファイルに書く
  /// </summary>
  static void SaveConfig(const Config &config);

  static constexpr float kGravity_ = 9.8f;          // 本当の重力加速度（m/秒²）
  static constexpr float kMegaPascal_ = 1.0e6f;     // 1 MPa（Pa）

  Object3dRenderer *renderer_ = nullptr;
  Config config_;
  const Object3d *anchor_ = nullptr;
  std::string shapeName_;
  const Shape *shape_ = nullptr;
  Matrix4x4 frame_{}; // 建物の中 → ワールド（置き場所の位置と向き）

  std::vector<EnemyPart *> parts_; // 芯（シーンの敵の一覧が持つ。壊れたら nullptr）
  int aliveParts_ = 0;

  std::unique_ptr<State> state_; // 今の状態

  const FracturePieceSet *pieceSet_ = nullptr; // 箱を割った形（FractureCache が持つ）
  BondGraph bondGraph_;                        // 破片とつながり（建物の中の座標）
  std::vector<int> nodeBoxes_;                 // 破片ごとの、元の箱の番号（bondGraph_ の破片の順）
  std::vector<int> nodePieces_;                // 破片ごとの、形セットの破片の番号（bondGraph_ の破片の順）

  std::unique_ptr<CollapseSimulation> collapse_; // 崩れの計算（崩れ始めてから作る）
  std::vector<PieceView> pieceViews_;            // 破片を描く物（bondGraph_ の破片の順。崩れ始めてから作る）
  float collapseTime_ = 0.0f;                    // 崩れ始めてからの秒数
  float lastStepMilliseconds_ = 0.0f;            // 最後のフレームの崩れの計算の時間（ミリ秒）
  float maxStepMilliseconds_ = 0.0f;             // 崩れ始めてからの、崩れの計算の時間の最大（ミリ秒）

  std::unique_ptr<Object3d> root_;               // 位置と向き
  std::vector<std::unique_ptr<Object3d>> boxes_; // 箱（root_ の子）
};
