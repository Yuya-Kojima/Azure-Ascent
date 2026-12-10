#include "Audio/SoundManager.h"
#include <Windows.h>
#include <memory>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl.h>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "Mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace Engine {

using namespace Microsoft::WRL;

namespace {

inline std::wstring ToWide(const std::string &s) {
  if (s.empty()) {
    return {};
  }

  const int len = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, nullptr, 0);
  assert(len > 0);

  std::wstring ws(static_cast<size_t>(len), L'\0');
  MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, ws.data(), len);

  ws.pop_back();
  return ws;
}

// CoTaskMemAlloc で確保されたメモリを unique_ptr から解放する
struct CoTaskMemDeleter {
  void operator()(void *p) const { CoTaskMemFree(p); }
};

} // namespace

SoundManager *SoundManager::GetInstance() {
  static SoundManager instance;
  return &instance;
}

void SoundManager::Initialize(IXAudio2 *xAudio2) {

  HRESULT result;

  result = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);

  assert(SUCCEEDED(result));

  assert(xAudio2);
  xAudio2_ = xAudio2;
}

void SoundManager::Finalize() {
  StopBGM();

  // SE voice 破棄
  for (IXAudio2SourceVoice *v : seVoices_) {
    if (!v) {
      continue;
    }
    v->Stop();
    v->FlushSourceBuffers();
    v->DestroyVoice();
  }
  seVoices_.clear();
  seVoiceKeys_.clear();

  assert(!bgmVoice_ && "Finalize(): BGM voice still alive");
  assert(seVoices_.empty() && "Finalize(): SE voices still alive");

  sounds_.clear();

  xAudio2_ = nullptr;

  HRESULT result;

  result = MFShutdown();
  assert(SUCCEEDED(result));
}

void SoundManager::Update() {
  // 再生が終わったSE voiceを回収
  auto it = seVoices_.begin();
  while (it != seVoices_.end()) {
    IXAudio2SourceVoice *v = *it;
    if (!v) {
      it = seVoices_.erase(it);
      continue;
    }

    XAUDIO2_VOICE_STATE state{};
    v->GetState(&state);

    if (state.BuffersQueued == 0) {
      v->Stop();
      v->FlushSourceBuffers();
      v->DestroyVoice();

      seVoiceKeys_.erase(v);

      it = seVoices_.erase(it);
    } else {
      ++it;
    }
  }
}

SoundManager::SoundData
SoundManager::SoundLoadFile(const std::string &filename) {
  // 1) SourceReader作成
  const std::wstring wpath = ToWide(filename);

  ComPtr<IMFSourceReader> reader;
  HRESULT hr = MFCreateSourceReaderFromURL(wpath.c_str(), nullptr, &reader);
  assert(SUCCEEDED(hr));

  // 2) 出力をPCMに固定
  ComPtr<IMFMediaType> pcmType;
  hr = MFCreateMediaType(&pcmType);
  assert(SUCCEEDED(hr));

  hr = pcmType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  assert(SUCCEEDED(hr));
  hr = pcmType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
  assert(SUCCEEDED(hr));

  hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr,
                                   pcmType.Get());
  assert(SUCCEEDED(hr));

  // 3) 確定したメディアタイプ → WAVEFORMATEXへ
  ComPtr<IMFMediaType> outType;
  hr = reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                   &outType);
  assert(SUCCEEDED(hr));

  WAVEFORMATEX *rawWaveFormat = nullptr;
  UINT32 wfSize = 0;
  hr = MFCreateWaveFormatExFromMFMediaType(outType.Get(), &rawWaveFormat,
                                           &wfSize);
  // 受け取ったメモリは wf が破棄されるときに CoTaskMemFree で解放される
  std::unique_ptr<WAVEFORMATEX, CoTaskMemDeleter> wf(rawWaveFormat);
  assert(SUCCEEDED(hr));
  assert(wf);

  SoundData sd{};
  sd.waveFormat.resize(wfSize);
  std::memcpy(sd.waveFormat.data(), wf.get(), wfSize);

  // reserve（再生時間から概算）
  {
    PROPVARIANT var{};
    PropVariantInit(&var);

    hr = reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,
                                          MF_PD_DURATION, &var);

    if (SUCCEEDED(hr) && var.vt == VT_UI8) {
      const ULONGLONG duration100ns = var.uhVal.QuadPart; // 100ns単位
      constexpr double kHundredNanosecondsPerSecond = 10000000.0; // 1 秒あたりの 100ns の数
      const double seconds = static_cast<double>(duration100ns) / kHundredNanosecondsPerSecond;

      const WAVEFORMATEX *wfex = sd.GetWfex();
      if (wfex && wfex->nAvgBytesPerSec > 0) {
        const size_t estimated = static_cast<size_t>(
            seconds * static_cast<double>(wfex->nAvgBytesPerSec));

        // ちょい多めに確保（再確保防止）
        constexpr size_t kReserveMarginDivisor = 8; // 見積もりの 1/8 を余分に確保する
        sd.buffer.reserve(estimated + (estimated / kReserveMarginDivisor));
      }
    }

    PropVariantClear(&var);
  }

  // 4) PCMデータを全部読む
  while (true) {
    DWORD streamIndex = 0;
    DWORD flags = 0;
    LONGLONG timestamp = 0;
    ComPtr<IMFSample> sample;

    hr = reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0,
                            &streamIndex, &flags, &timestamp, &sample);
    assert(SUCCEEDED(hr));

    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
      break;
    }
    if (!sample) {
      continue;
    }

    ComPtr<IMFMediaBuffer> buffer;
    hr = sample->ConvertToContiguousBuffer(&buffer);
    assert(SUCCEEDED(hr));

    BYTE *data = nullptr;
    DWORD maxLen = 0;
    DWORD curLen = 0;
    hr = buffer->Lock(&data, &maxLen, &curLen);
    assert(SUCCEEDED(hr));

    if (curLen > 0) {
      const size_t old = sd.buffer.size();
      sd.buffer.resize(old + curLen);
      std::memcpy(sd.buffer.data() + old, data, curLen);
    }

    buffer->Unlock();
  }

  assert(!sd.buffer.empty());
  return sd;
}

void SoundManager::Load(const std::string &key, const std::string &filename) {
  assert(xAudio2_ && "SoundManager::Initialize must be called before Load().");

  if (sounds_.find(key) != sounds_.end()) {
    return;
  }

  SoundData sd = SoundLoadFile(filename);
  sounds_.emplace(key, std::move(sd));
}

void SoundManager::Load(const std::span<const SoundAsset> &assets) {
  for (const SoundAsset &asset : assets) {
    Load(asset.key, asset.path);
  }
}

void SoundManager::Unload(const std::string &key) {
  auto it = sounds_.find(key);
  if (it == sounds_.end()) {
    return;
  }

  // 再生中のSEのUnload禁止
  assert(seVoices_.empty() &&
         "Unload() while SE is playing is dangerous. StopAllSE() first.");

  if (bgmVoice_ && bgmKey_ == key) {
    StopBGM();
  }

  sounds_.erase(it);
}

void SoundManager::PlaySE(const std::string &key, float volume, float pitchRatio) {
  assert(xAudio2_ &&
         "SoundManager::Initialize must be called before PlaySE().");

  auto it = sounds_.find(key);
  assert(it != sounds_.end() && "Sound key not found. Call Load() first.");

  const SoundData &sd = it->second;
  assert(!sd.buffer.empty());

  IXAudio2SourceVoice *voice = nullptr;
  HRESULT hr = xAudio2_->CreateSourceVoice(&voice, sd.GetWfex());
  assert(SUCCEEDED(hr));

  if (volume != 1.0f) {
    voice->SetVolume(volume);
  }
  if (pitchRatio != 1.0f) {
    voice->SetFrequencyRatio(pitchRatio);
  }

  XAUDIO2_BUFFER buf{};
  buf.pAudioData = sd.buffer.data();
  buf.AudioBytes = static_cast<UINT32>(sd.buffer.size());
  buf.Flags = XAUDIO2_END_OF_STREAM;

  hr = voice->SubmitSourceBuffer(&buf);
  assert(SUCCEEDED(hr));
  hr = voice->Start();
  assert(SUCCEEDED(hr));

  // 再生終了後Updateで回収
  seVoices_.push_back(voice);
  seVoiceKeys_[voice] = key;
}

void SoundManager::PlaySE_Once(const std::string &key) {

  for (IXAudio2SourceVoice *v : seVoices_) {
    if (!v) {
      continue;
    }

    auto it = seVoiceKeys_.find(v);
    if (it == seVoiceKeys_.end()) {
      continue;
    }

    // 同じkeyのvoiceだけ見る
    if (it->second != key) {
      continue;
    }

    XAUDIO2_VOICE_STATE st{};
    v->GetState(&st);

    // まだ鳴ってるなら無視
    if (st.BuffersQueued > 0) {
      return;
    }
  }

  PlaySE(key);
}

void SoundManager::PlayBGM(const std::string &key) {
  assert(xAudio2_ &&
         "SoundManager::Initialize must be called before PlayBGM().");

  auto it = sounds_.find(key);
  assert(it != sounds_.end() && "Sound key not found. Call Load() first.");

  if (bgmVoice_ && bgmKey_ == key) {
    return; // 既に同じBGMが鳴っている
  }

  StopBGM();

  const SoundData &sd = it->second;
  assert(!sd.buffer.empty());

  HRESULT hr = xAudio2_->CreateSourceVoice(&bgmVoice_, sd.GetWfex());
  assert(SUCCEEDED(hr));

  XAUDIO2_BUFFER buf{};
  buf.pAudioData = sd.buffer.data();
  buf.AudioBytes = static_cast<UINT32>(sd.buffer.size());
  buf.Flags = XAUDIO2_END_OF_STREAM;
  buf.LoopCount = XAUDIO2_LOOP_INFINITE;

  hr = bgmVoice_->SubmitSourceBuffer(&buf);
  assert(SUCCEEDED(hr));
  bgmVoice_->SetVolume(bgmVolume_);
  hr = bgmVoice_->Start();
  assert(SUCCEEDED(hr));

  bgmKey_ = key;
}

void SoundManager::StopBGM() {
  if (!bgmVoice_) {
    bgmKey_.clear();
    return;
  }
  bgmVoice_->Stop();
  bgmVoice_->FlushSourceBuffers();
  bgmVoice_->DestroyVoice();
  bgmVoice_ = nullptr;
  bgmKey_.clear();
}

void SoundManager::SetBGMVolume(float volume) {
  bgmVolume_ = volume;
  if (bgmVoice_) {
    bgmVoice_->SetVolume(bgmVolume_);
  }
}

bool SoundManager::Exists(const std::string &key) const {
  return sounds_.find(key) != sounds_.end();
}

void SoundManager::StopAllSE() {
  // いま鳴っているSEをすべて停止し、voiceも破棄する
  for (IXAudio2SourceVoice *v : seVoices_) {
    if (!v) {
      continue;
    }
    v->Stop();
    v->FlushSourceBuffers();
    v->DestroyVoice();
  }
  seVoices_.clear();
  seVoiceKeys_.clear();
}

} // namespace Engine