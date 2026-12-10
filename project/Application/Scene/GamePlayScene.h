#pragma once
#include "Core/GameTime.h"
#include "Audio/SoundManager.h"
#include "Core/EngineBase.h"
#include "Math/MathUtil.h"
#include "Scene/BaseScene.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine { class Sprite; }
namespace Engine { class Object3d; }
namespace Engine { class SpriteRenderer; }
namespace Engine { class Object3dRenderer; }
namespace Engine { class InputKeyState; }
namespace Engine { class Input; }
namespace Engine { class ParticleEmitter; }
namespace Engine { class PostProcess; }
namespace Engine { class BillboardParticleEmitter; }
namespace Engine { class MeshParticleEmitter; }
class StageIntro;
class GameOverSequence;
class ClearSequence;
class SkipHold;
class StageLighting;
class RoarDistortion;
namespace Engine { class CloudSea; }
class CloudSeaEvents;
class GameHud;
class ResultSequence;
class PauseMenu;
class ScoreKeeper;
class FloatingFortress;
class InterceptCue;
class SerpentCameraDirector;
class BossCameraDirector;

namespace Engine {
class DebugCamera;
}

#include "Actor/Boss.h"
#include "Actor/Enemy.h"
#include "Actor/MechSerpent.h"
#include "Actor/Player.h"
#include "Camera/RailCamera.h"
#include "Framework/ActorRef.h"
#include "Render/SkyBox/SkyBox.h"
#include "Actor/BossConfig.h"
#include "Actor/Behavior/ZakoBehaviorConfig.h"
#include "Score/ScoreConfig.h"
#include "Scene/State/GamePlayState.h"
#include "Spawn/EnemySpawner.h"


class GamePlayScene : public Engine::BaseScene {

private: // メンバ変数(ゲーム用)
  // カメラ
  std::unique_ptr<Engine::GameCamera> camera_ = nullptr;
  Engine::Transform cameraTransform_{};

  // レールカメラ
  std::unique_ptr<RailCamera> railCamera_ = nullptr;
  std::vector<Engine::Vector3> waypoints_;

  // スカイボックス
  std::unique_ptr<Engine::Skybox> skybox_ = nullptr;

  // プレイヤー
  std::unique_ptr<Player> player_ = nullptr;

  // デバッグカメラ
  std::unique_ptr<Engine::DebugCamera> debugCamera_ = nullptr;

  // デバッグカメラスイッチ
  bool useDebugCamera_ = false;

  // 描く物ごとの表示の切り替え（ImGui から、どの物が画面に映っているかを確かめる）
  struct DrawToggles {
    bool sky = true;          // 空
    bool sceneObjects = true; // レベルに置いた物
    bool enemies = true;      // 敵・砦・大蛇
    bool clearLight = true;   // クリア演出の光の粒・光の玉・柱・天辺の玉
    bool player = true;       // 自機
    bool actors = true;       // 弾など
    bool cloudSea = true;     // 雲海
    bool particles = true;    // パーティクル・エフェクト
    bool trails = true;       // リボントレイル
    bool ui = true;           // 2D の表示
    bool railLine = true;     // レールの道筋と今の位置の印
    bool flightPath = false;  // クリア後のドラゴンの通った跡・行き先・リザルトの画面の枠
    int skyDebugView = 0;     // 空の確認用の表示（0: ふつう, 1: 向き, 2: 雲のノイズ, 3: 晴れの割合）
  };
  DrawToggles drawToggles_;

  // プレイ/ストップモードフラグ
  bool previousGlobalPlayMode_ = false;
  bool isPaused_ = false;
  bool doStep_ = false;
  float playStartT_ = 0.0f; // Play開始時のtの値を保存しておく変数

  // 今のゲームの進行の状態
  std::unique_ptr<GamePlayState> state_;

  // 評価: 点の入り方とランクの基準、1 回のプレイの点と撃墜率、HUD、クリアしたあとのリザルト
  ScoreConfig scoreConfig_;
  // ボスの調整値（出てくるボスに渡す）
  BossConfig bossConfig_;
  // 雑魚の動きの調整値（出てくる雑魚の動きに渡す）
  ZakoBehaviorConfig zakoBehaviorConfig_;
  std::unique_ptr<ScoreKeeper> scoreKeeper_;
  std::unique_ptr<GameHud> hud_;
  std::unique_ptr<ResultSequence> resultSequence_;

  // ポーズ画面（プレイ中に開き、開いている間は世界の時間を止める）
  std::unique_ptr<PauseMenu> pauseMenu_;
  static constexpr float kPauseBgmVolume_ = 0.35f; // ポーズ中の BGM の音量（0〜1）
  // リトライ・拠点へ戻るときの白い雲の遷移
  static constexpr float kCloudTransitionSec_ = 1.0f; // 秒
  static constexpr Engine::Vector4 kCloudTransitionColor_ = {1.0f, 1.0f, 1.0f, 1.0f};

  // ステージ開始演出
  std::unique_ptr<StageIntro> stageIntro_;
  // Play 開始時に開始演出を再生するか
  bool playIntroOnStart_ = true;
  // 開始の合図（操作開始の瞬間に鳴らすドラゴンの吠え声）の音量
  static constexpr float kRoarSeVolume_ = 1.0f;
  // 羽ばたきを進める1フレームの時間（秒）
  static constexpr float kWingDeltaTime_ = Engine::kFixedDeltaTime;

  // ゲームオーバーの空中の演出
  std::unique_ptr<GameOverSequence> gameOverSequence_;
  // クリア演出（ボスへの最後の一撃からリザルトの直前まで）
  std::unique_ptr<ClearSequence> clearSequence_;
  // デバッグでボスなしにクリア演出を始めるときの、仮のボスの位置（レールカメラの前への距離）と大きさ
  static constexpr float kDebugBossDistance_ = 60.0f;
  static constexpr float kDebugBossSize_ = 10.0f;
  // 開始演出・ゲームオーバー演出・クリア演出を飛ばす長押し
  std::unique_ptr<SkipHold> skipHold_;
  // ゲームオーバーとクリア演出の間、世界の時間の速さを足していき、1 を超えたフレームだけ世界を進める
  float worldTimeCarry_ = 0.0f;

  // 開始演出のあと、HUD と照準が現れるまでの時間（秒）
  float hudFadeSec_ = 0.3f;
  float hudFadeTimer_ = 0.3f;

  // 空・光・霧・ポストエフェクトの値
  std::unique_ptr<StageLighting> stageLighting_;
  float skyTimer_ = 0.0f; // 雲を流すための経過時間（秒）

  // 咆哮の空間のゆがみ
  std::unique_ptr<RoarDistortion> roarDistortion_;

  // 雲海と、雲海を動かす出来事（盛り上がり・裂け目）
  std::unique_ptr<Engine::CloudSea> cloudSea_;
  std::unique_ptr<CloudSeaEvents> cloudSeaEvents_;

  // ヒットストップタイマー（被弾・ボス演出用）
  int hitStopTimer_ = 0;
  int hitStopBossPartFrames_ = 6;      // ボス部位破壊・死亡演出時のヒットストップ（デフォルト6フレーム）
  int hitStopCooldown_ = 4;           // 連続着弾による多重停止を防ぐクールダウン
  int hitStopCooldownTimer_ = 0;
  // 自機の被弾
  static constexpr int kPlayerDamagedHitStopFrames_ = 5;        // ヒットストップのフレーム数
  static constexpr float kPlayerDamagedShakeIntensity_ = 0.5f;  // カメラの揺れの強さ
  static constexpr float kPlayerDamagedShakeSeconds_ = 0.2f;    // カメラの揺れの秒数

  // ダミー敵管理
  std::vector<std::unique_ptr<Enemy>> runtimeEnemies_;
  // 浮かぶ砦（部品は runtimeEnemies_ に入る）
  std::vector<std::unique_ptr<FloatingFortress>> fortresses_;
  static inline const std::string kFortressPrefabName_ = "FloatingFortress"; // 砦を出す出し方の名前
  static constexpr float kFortressDestroyedShakeIntensity_ = 0.8f;              // 砦の爆発でカメラを揺らす強さ
  static constexpr float kFortressDestroyedShakeSeconds_ = 0.5f;                // 砦の爆発でカメラを揺らす秒数
  // 区間 3 の大蛇の出番（部品は runtimeEnemies_ に入る）
  std::vector<std::unique_ptr<MechSerpent>> serpents_;
  static inline const std::string kSerpentPrefabName_ = "MechSerpent"; // 大蛇を出す出し方の名前
  // 迎撃の印（大蛇の光る節のまわりの放電と、自機へ走る電撃）
  std::unique_ptr<InterceptCue> interceptCue_;
  // 大蛇の出来事でカメラとレールを動かす
  std::unique_ptr<SerpentCameraDirector> serpentCamera_;
  // 出ているボス（いなければ Get() が nullptr）
  Engine::ActorRef<Boss> boss_;
  // ボスの出来事でカメラを動かす
  std::unique_ptr<BossCameraDirector> bossCamera_;
  std::vector<Enemy *> enemyPtrs_;

  // ロード済みスプラインデータ (Blender JSON等から)
  std::unordered_map<std::string, std::vector<Engine::Vector3>> loadedSplines_;
  void LoadSplines(); // splines.jsonを読み込んでloadedSplines_に格納

  // スポーンイベント
  std::vector<SpawnEvent> spawnEvents_;
  // 敵の出し方（雑魚・ボス・浮かぶ砦・大蛇）
  std::unique_ptr<EnemySpawner> zakoSpawner_;
  std::unique_ptr<EnemySpawner> bossSpawner_;
  std::unique_ptr<EnemySpawner> fortressSpawner_;
  std::unique_ptr<EnemySpawner> serpentSpawner_;
  static inline const std::string kBossPrefabName_ = "Boss"; // ボスを出す出し方の名前

  // 動的配置オブジェクト (ドラッグ＆ドロップで追加された背景・モデル等)
  std::vector<std::unique_ptr<Engine::Object3d>> sceneObjects_;
  // 配置オブジェクトのうち、敵を隠す箱（ワールド → 箱の中の座標の行列。毎フレーム作り直す）
  std::vector<Engine::Matrix4x4> lockOnOccluders_;
  static constexpr float kMinOccluderSize_ = 1.0e-4f; // 敵を隠す箱にする、モデルの各辺の長さの下限（モデルの座標の単位）

  // ドラッグ中のプレビュー用オブジェクト
  std::unique_ptr<Engine::Object3d> previewObject_ = nullptr;
  std::string previewModelPath_ = "";
  bool isPreviewHovering_ = false;


  // ポストエフェクト
  bool isGrayscale_ = false;

  // エディタ用：選択中のオブジェクトタイプ
  enum class EditorSelectType {
    None,
    RailCamera,
    Environment,
    SceneObject,
    SpawnEvent,
    Player,
    Effect,
    Prefab
  };
  EditorSelectType currentSelectType_ = EditorSelectType::None;
  int selectedWaypointIndex_ = -1;
  int selectedSceneObjectIndex_ = -1;
  int selectedSpawnEventIndex_ = -1;

  // プレハブ編集用
  std::string selectedPrefabName_ = "";
  std::unique_ptr<Enemy> tempPrefabEditEnemy_ = nullptr;

public: // Undo/Redo用アクセッサ
  std::vector<SpawnEvent> &GetSpawnEvents() { return spawnEvents_; }
  void SelectSpawnEvent(int index) {
    selectedSpawnEventIndex_ = index;
    currentSelectType_ =
        (index >= 0) ? EditorSelectType::SpawnEvent : EditorSelectType::None;
  }

public: // メンバ関数
  GamePlayScene();
  ~GamePlayScene() override;

  /// <summary>
  /// ヒットストップの要求（フレーム数指定、複数回呼ばれた場合は長い方を優先）
  /// </summary>
  void RequestHitStop(int frames);

  /// <summary>
  /// ステージで使う重い準備（敵のモデルを読んで割っておく、効果音・BGM を読む）
  /// 済んでいればすぐ戻るので、起動時とシーンの初期化の両方で呼ぶ
  /// </summary>
  static void PreloadResources(Engine::EngineBase *engine);

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(Engine::EngineBase *engine) override;

  /// <summary>
  /// 終了
  /// </summary>
  void Finalize() override;

  /// <summary>
  /// 更新
  /// </summary>
  void Update() override;

  /// <summary>
  /// 描画
  /// </summary>
  void Draw() override;

  /// <summary>
  /// 2Dオブジェクト描画
  /// </summary>
  void Draw2D() override;

  /// <summary>
  /// 3Dオブジェクト描画
  /// </summary>
  void Draw3D() override;

  /// <summary>
  /// エディタ用UIとGizmoの描画
  /// </summary>
  void DrawEditorUI() override;
  void OnFileDropped(const std::string &filePath,
                     Engine::Vector2 ndcPos) override;
  void OnDragHovering(const std::string &filePath,
                      Engine::Vector2 ndcPos) override;
  void OnDragHoverEnd() override;

  // Waypoint
  void AppendWaypoint(const Engine::Vector3 &pos);

  //=======================
  // 進行の状態（GamePlayState の派生クラス）から呼ぶ
  //=======================

  /// <summary>
  /// ステージ開始演出を始める（レールを止め、操作開始時の自機とカメラの位置を決めてから渡す）
  /// </summary>
  void StartIntro();

  /// <summary>
  /// 開始演出で、自機の操作が始まったか
  /// </summary>
  bool IsIntroControlStarted() const;

  /// <summary>
  /// 開始演出から操作へ移る（開始演出を見たことを覚え、翼を操作に戻す）
  /// </summary>
  void FinishIntro();

  /// <summary>
  /// ゲームオーバーの空中の演出を始める（レール・BGM を止める）
  /// </summary>
  void StartGameOver();

  /// <summary>
  /// ボスなしでレールが終わったとき、すぐにリザルトを出し始める（点を確定し、記録を書く）
  /// </summary>
  void StartClear();

  /// <summary>
  /// ボスへの最後の一撃で、クリア演出を始める（点を確定し、記録を書き、レール・BGM を止める）
  /// </summary>
  void StartClearSequence(const BossLastHit &hit);

  /// <summary>
  /// リザルトの更新（選んだら次のシーンへ）
  /// </summary>
  void UpdateClear();

  /// <summary>
  /// 自機が倒れたか
  /// </summary>
  bool IsPlayerDead() const;

  /// <summary>
  /// レールの終わりまで進んだか
  /// </summary>
  bool IsRailFinished() const;

  /// <summary>
  /// ボスが出ていて、まだ消えていないか
  /// </summary>
  bool IsBossAlive() const;

  /// <summary>
  /// 開始演出のあと、HUD と照準を薄い状態から現す
  /// </summary>
  void UpdateHudFadeIn();

  /// <summary>
  /// 開始演出のレールの速さの割合（0 で止まる、1 で普通）
  /// </summary>
  float GetIntroRailSpeedRatio() const;

  /// <summary>
  /// ゲームオーバーの演出が決める、世界の時間の速さ
  /// </summary>
  float GetGameOverTimeScale() const;

  /// <summary>
  /// クリア演出の間の世界の時間の速さ（演出をしていなければ 1）
  /// </summary>
  float GetClearTimeScale() const;

  /// <summary>
  /// ゲームオーバーの演出を進め、演出のカメラを返す（演出をしていなければ nullptr）
  /// </summary>
  /// <param name="canMove">演出を進めてよいか</param>
  const Engine::ICamera *UpdateGameOverScreen(bool canMove);

  /// <summary>
  /// クリア演出を進め、演出のカメラを返す（演出をしていなければ nullptr）
  /// </summary>
  /// <param name="canMove">演出を進めてよいか</param>
  const Engine::ICamera *UpdateClearScreen(bool canMove);

  /// <summary>
  /// ゲームオーバーの演出が決める HUD の濃さ
  /// </summary>
  float GetGameOverHudAlpha() const;

  /// <summary>
  /// クリア演出が決める HUD の濃さ
  /// </summary>
  float GetClearHudAlpha() const;

  /// <summary>
  /// リザルトを出しているか
  /// </summary>
  bool IsResultActive() const;

  /// <summary>
  /// リザルトを描く
  /// </summary>
  void DrawResult();

  /// <summary>
  /// ゲームオーバーの黒い幕と「GAME OVER」のカードを描く
  /// </summary>
  void DrawGameOverScreen();

private:
  /// <summary>
  /// レールの時刻 spawnTime のカメラの高さの位置と、レールの右・上・前の向き（出現のずれを測る基準）
  /// </summary>
  Engine::ICamera::WorldAxes CalcRailSpawnAxes(float spawnTime) const;

  /// <summary>
  /// 進行の状態を next に入れ替え、入ったときの準備をさせる
  /// </summary>
  void ChangeState(std::unique_ptr<GamePlayState> next);

  /// <summary>
  /// ボスへの最後の一撃を今の状態に知らせ、次の状態が返ってきたら入れ替える
  /// </summary>
  void NotifyBossLastHit(const BossLastHit &hit);

  /// <summary>
  /// ステージ開始演出の更新（レールの加速・吠え声の合図・姿勢を渡し、飛び出しに合わせて操作を開始する）
  /// </summary>
  void UpdateIntro();

  /// <summary>
  /// 開始演出から操作へ移る間、演出が決める自機の位置・向きと操作の位置・向きを混ぜる
  /// </summary>
  void BlendPlayerWithIntro();

  /// <summary>
  /// ゲームオーバーの空中の演出の更新（自機の位置・向き・翼を渡し、合図で拠点への遷移を始める）
  /// </summary>
  void UpdateGameOver();

  /// <summary>
  /// クリア演出の大爆発で、ボスの体を割った破片を飛び散らせる
  /// </summary>
  void SpawnBossDebris(const Boss &boss);

  /// <summary>
  /// 点を確定し、記録を書き、リザルトに出す結果を渡しておく
  /// </summary>
  void FinishStageResult();

  /// <summary>
  /// クリア演出の更新（ボス・自機・HUD を演出に合わせ、出来事で音・ボス・リザルトを動かす）
  /// </summary>
  void UpdateClearSequence();

  /// <summary>
  /// ポーズ画面の更新（プレイ中に開き、選んだら再開・次のシーンへ）
  /// </summary>
  /// <param name="input">操作を受けるときの入力。nullptr なら操作を受けない</param>
  /// <returns>このフレームの世界を止めるか（開いたフレームと閉じたフレームも止める）</returns>
  bool UpdatePauseMenu(Engine::Input *input);

  /// <summary>
  /// 拠点へ降りずに、雲を抜けてもう一度ステージの開始演出から始める
  /// </summary>
  void RetryStage();

  /// <summary>
  /// 雲を抜けて降下し、ステージセレクト（雲の下の拠点）へ戻る
  /// </summary>
  void ReturnToBase();

  /// <summary>
  /// ボスが出るレールの進み具合（ボスがいなければレールの終わり）
  /// </summary>
  float GetBossSpawnTime() const;

  /// <summary>
  /// 空・雲海・光・霧・ポストエフェクトを設定する
  /// </summary>
  void ApplySkyAndLighting();

  void SpawnSceneObject(const std::string &modelPath, const Engine::Vector3 &position);

  /// <summary>
  /// 出た敵として数え、自機の弾で倒されたら、最後に当たった弾の射撃番号つきで撃破を数える
  /// </summary>
  /// <param name="enemy">数える敵（自爆で消えたときは撃破に数えない）</param>
  /// <param name="spawnTime">出たときのレールの進み具合</param>
  void CountEnemyForScore(Enemy *enemy, float spawnTime);

  /// <summary>
  /// 出す物の名前 prefabName に合う出し方を返す
  /// </summary>
  EnemySpawner &SelectSpawner(const std::string &prefabName);

  /// <summary>
  /// 敵を出すときに使う道具を、今シーンが持っている物でそろえる
  /// </summary>
  SpawnContext MakeSpawnContext();

  /// <summary>
  /// 出した物をそれぞれの一覧に入れる。ボスが出ていればボス戦を始める
  /// </summary>
  void AddSpawned(SpawnResult result);

  /// <summary>
  /// ボス戦を始める（ボスを覚え、倒されたらクリア演出を始めるようにし、BGM を変えてレールを遅くする）
  /// </summary>
  void OnBossSpawned(Boss *boss);

  /// <summary>
  /// 出ている敵と砦と大蛇をすべて消す
  /// </summary>
  void ClearRuntimeEnemies();

  /// <summary>
  /// レベルデータの読み込み
  /// </summary>
  void LoadLevel(const std::string &filename = "level_editor.json");

  /// <summary>
  /// レベルデータの保存
  /// </summary>
  void SaveLevel(const std::string &filename = "level_editor.json");

  /// <summary>
  /// カメラレール（waypoints と顔の向きのキー）を camera_rail.json に保存
  /// </summary>
  void SaveCameraRail();

  /// <summary>
  /// インスペクターの「カメラの向き」欄（顔の向きのキーの一覧・追加・削除・保存）
  /// </summary>
  void DrawLookKeysUI();

private: // メンバ変数(システム用)
private:
  /*ポインタ参照
  ------------------*/
  // エンジン
  Engine::EngineBase *engine_ = nullptr;
};
