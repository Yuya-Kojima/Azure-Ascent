#pragma once
#include <cassert>
#include <cstring>
#include <fstream>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>
#include <xaudio2.h>

class SoundManager {

public:
  // 音声データ
  struct SoundData {
    // 波形フォーマット
    // WAVEFORMATEX wfex;

    // 音声のWaveFormatを“サイズごと”保持する
    std::vector<BYTE> waveFormat;

    // バッファ
    std::vector<BYTE> buffer;

    const WAVEFORMATEX *GetWfex() const {
      assert(waveFormat.size() >= sizeof(WAVEFORMATEX));
      return reinterpret_cast<const WAVEFORMATEX *>(waveFormat.data());
    }
    WAVEFORMATEX *GetWfex() {
      return reinterpret_cast<WAVEFORMATEX *>(waveFormat.data());
    }
    UINT32 GetWfexSize() const {
      return static_cast<UINT32>(waveFormat.size());
    }
  };

  // 読み込む音 1 つぶん
  struct SoundAsset {
    const char *key;  // 鳴らすときに使う名前
    const char *path; // 音のファイル
  };

  /// <summary>
  /// インスタンス取得
  /// </summary>
  static SoundManager *GetInstance();

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(IXAudio2 *xAudio2);

  /// <summary>
  /// 終了
  /// </summary>
  void Finalize();

  /// <summary>
  /// 更新
  /// </summary>
  void Update();

  void Load(const std::string &key, const std::string &filename);
  /// <summary>
  /// 表の音を順に読み込む（読み込み済みの名前は飛ばす）
  /// </summary>
  void Load(const std::span<const SoundAsset> &assets);
  void Unload(const std::string &key);

  void PlaySE(const std::string &key, float volume = 1.0f, float pitchRatio = 1.0f);
  void PlaySE_Once(const std::string &key);

  void PlayBGM(const std::string &key);
  void StopBGM();

  /// <summary>
  /// BGM の音量（0〜1）。鳴っている BGM と、このあと鳴らす BGM に掛かる
  /// </summary>
  void SetBGMVolume(float volume);

  bool Exists(const std::string &key) const;

  SoundData SoundLoadFile(const std::string &filename);

  void StopAllSE();

  // ↓ここからは旧サウンド用関数

  ///// <summary>
  ///// waveファイルを読み込む
  ///// </summary>
  ///// <param name="filename">ファイル名</param>
  ///// <returns></returns>
  // SoundData SoundLoadFile(const std::string &filename);

  ///// <summary>
  ///// 音声データの解放
  ///// </summary>
  ///// <param name="soundData"></param>
  // void SoundUnload(SoundData *soundData);

  ///// <summary>
  ///// サウンド再生
  ///// </summary>
  ///// <param name="xAudio2">再生するためのxAudio2</param>
  ///// <param
  ///// name="soundData">音声データ(波形データ、サイズ、フォーマット)</param>
  // void SoundPlayWave(IXAudio2 *xAudio2, const SoundData &soundData);

  // void SoundPlayWave(const SoundData &soundData);

private:
  SoundManager() = default;
  ~SoundManager() = default;
  SoundManager(const SoundManager &) = delete;
  SoundManager &operator=(const SoundManager &) = delete;

private:
  IXAudio2 *xAudio2_ = nullptr;

  // std::vector<IXAudio2SourceVoice *> activeVoices_;

  std::unordered_map<std::string, SoundData> sounds_;

  // BGM（1本だけ）
  IXAudio2SourceVoice *bgmVoice_ = nullptr;
  std::string bgmKey_;
  float bgmVolume_ = 1.0f;

  // SE（使い捨てvoice。Updateで回収）
  std::vector<IXAudio2SourceVoice *> seVoices_;
  std::unordered_map<IXAudio2SourceVoice *, std::string> seVoiceKeys_;
};
