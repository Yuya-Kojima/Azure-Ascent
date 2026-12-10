#include "Input/Input.h"
#include <iterator>
#include <cassert>
#include <limits>

#pragma comment(lib, "xinput.lib")

namespace Engine {

namespace {
// KeyCode ごとの DirectInput のキー番号（KeyCode の番号で引く。KeyCode と同じ順）
constexpr BYTE kDikTable[] = {
    DIK_A, DIK_B, DIK_C, DIK_D, DIK_E, DIK_F, DIK_G, DIK_H, DIK_I,
    DIK_J, DIK_K, DIK_L, DIK_M, DIK_N, DIK_O, DIK_P, DIK_Q, DIK_R,
    DIK_S, DIK_T, DIK_U, DIK_V, DIK_W, DIK_X, DIK_Y, DIK_Z,

    DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT,

    DIK_RETURN,   // Enter
    DIK_SPACE,    // Space
    DIK_ESCAPE,   // Escape
    DIK_TAB,      // Tab
    DIK_LSHIFT,   // Shift
    DIK_LCONTROL, // Control
};
// 表の数が KeyCode の数と違えばビルドを止める
static_assert(std::size(kDikTable) == static_cast<size_t>(KeyCode::Count),
              "kDikTable の数が KeyCode と合っていない");

BYTE ToDIK(KeyCode k) {
  const size_t index = static_cast<size_t>(k);
  // 表にない番号（Count など）は、どのキーにも当たらない 0 を返す
  if (index >= std::size(kDikTable)) {
    return 0;
  }
  return kDikTable[index];
}

// マウスのボタンごとの仮想キー番号（InputMouseState のボタンの番号と同じ順：0 左・1 右）
constexpr int kMouseVirtualKeys[] = {VK_LBUTTON, VK_RBUTTON};
constexpr SHORT kKeyDownBit = static_cast<SHORT>(0x8000); // GetAsyncKeyState で今押されているときに立つ bit
} // namespace

namespace {

// short [-32768,32767] を deadzone 付きで [-1,1] に正規化
inline float NormalizeStick(SHORT v, SHORT deadzone) {
  int vi = static_cast<int>(v);
  int av = (vi < 0) ? -vi : vi;
  if (av <= deadzone)
    return 0.0f;

  // deadzone を除いた範囲で [0,1]
  const float sign = (vi < 0) ? -1.0f : 1.0f;
  const float norm = (static_cast<float>(av - deadzone)) /
                     (static_cast<float>((std::numeric_limits<SHORT>::max)()) - static_cast<float>(deadzone));
  return sign * (norm > 1.0f ? 1.0f : norm);
}

inline float NormalizeTrigger(BYTE v, BYTE threshold) {
  if (v <= threshold)
    return 0.0f;
  return (static_cast<float>(v - threshold)) /
         (static_cast<float>((std::numeric_limits<BYTE>::max)()) - static_cast<float>(threshold));
}

inline void FillButtonsFromXInput(
    WORD wButtons,
    std::array<bool, static_cast<size_t>(InputPadState::PadButton::Count)>
        &out) {
  out.fill(false);

  using B = InputPadState::PadButton;

  // パッドのボタンと、XInput の押下ビットの対応表
  struct PadButtonBit {
    B button; // ボタン
    WORD bit; // XInput の wButtons の中のビット
  };
  static constexpr PadButtonBit kPadButtonBits[] = {
      {B::A, XINPUT_GAMEPAD_A},
      {B::B, XINPUT_GAMEPAD_B},
      {B::X, XINPUT_GAMEPAD_X},
      {B::Y, XINPUT_GAMEPAD_Y},
      {B::LB, XINPUT_GAMEPAD_LEFT_SHOULDER},
      {B::RB, XINPUT_GAMEPAD_RIGHT_SHOULDER},
      {B::Back, XINPUT_GAMEPAD_BACK},
      {B::Start, XINPUT_GAMEPAD_START},
      {B::LS, XINPUT_GAMEPAD_LEFT_THUMB},
      {B::RS, XINPUT_GAMEPAD_RIGHT_THUMB},
      {B::DPadUp, XINPUT_GAMEPAD_DPAD_UP},
      {B::DPadDown, XINPUT_GAMEPAD_DPAD_DOWN},
      {B::DPadLeft, XINPUT_GAMEPAD_DPAD_LEFT},
      {B::DPadRight, XINPUT_GAMEPAD_DPAD_RIGHT},
  };
  for (const PadButtonBit &entry : kPadButtonBits) {
    out[static_cast<size_t>(entry.button)] = (wButtons & entry.bit) != 0;
  }
}

} // namespace

void Input::Initialize(WindowSystem *windowSystem) {
  assert(windowSystem);
  windowSystem_ = windowSystem;

  keyboard_.Initialize(windowSystem_);

  // HRESULT hr;

  // DirectInput 作成
  // ComPtr<IDirectInput8> directInput = nullptr;
  // hr = DirectInput8Create(windowSystem_->GetHInstance(), DIRECTINPUT_VERSION,
  //                        IID_IDirectInput8, (void **)&directInput, nullptr);
  // assert(SUCCEEDED(hr));

  // キーボードデバイス
  // keyboard_ = nullptr;
  // hr = directInput->CreateDevice(GUID_SysKeyboard, &keyboard_, nullptr);
  // assert(SUCCEEDED(hr));

  // hr = keyboard_->SetDataFormat(&c_dfDIKeyboard);
  // assert(SUCCEEDED(hr));

  // hr = keyboard_->SetCooperativeLevel(windowSystem_->GetHwnd(),
  //                                     DISCL_FOREGROUND | DISCL_NONEXCLUSIVE |
  //                                         DISCL_NOWINKEY);
  // assert(SUCCEEDED(hr));
}

void Input::Update() {
  assert(windowSystem_);
  UpdateKeyboard_();
  UpdateMouse_();
  UpdatePad_();
}

const InputPadState &Input::Pad(int index) const {
  assert(0 <= index && index < static_cast<int>(pads_.size()));
  return pads_[index];
}

bool Input::IsKeyPress(KeyCode key) const {
  const BYTE dik = ToDIK(key);
  return (dik != 0) ? keyboard_.IsPressKey(dik) : false;
}
bool Input::IsKeyTrigger(KeyCode key) const {
  const BYTE dik = ToDIK(key);
  return (dik != 0) ? keyboard_.IsTriggerKey(dik) : false;
}
bool Input::IsKeyRelease(KeyCode key) const {
  const BYTE dik = ToDIK(key);
  return (dik != 0) ? keyboard_.IsReleaseKey(dik) : false;
}

bool Input::IsPadPress(PadButton button, int index) const {
  assert(0 <= index && index < (int)pads_.size());
  return pads_[index].IsPress(button);
}
bool Input::IsPadTrigger(PadButton button, int index) const {
  assert(0 <= index && index < (int)pads_.size());
  return pads_[index].IsTrigger(button);
}
bool Input::IsPadRelease(PadButton button, int index) const {
  assert(0 <= index && index < (int)pads_.size());
  return pads_[index].IsRelease(button);
}

void Input::UpdateKeyboard_() {

  keyboard_.Update();

  //// 前フレーム保存
  // std::memcpy(preKey_.data(), key_.data(), key_.size());

  // HRESULT hr = keyboard_->GetDeviceState((DWORD)key_.size(), key_.data());
  // if (FAILED(hr)) {
  //   hr = keyboard_->Acquire();
  //   if (SUCCEEDED(hr)) {
  //     hr = keyboard_->GetDeviceState((DWORD)key_.size(), key_.data());
  //   }
  //   if (FAILED(hr)) {
  //     std::memset(key_.data(), 0, key_.size());
  //   }
  // }
}

void Input::UpdateMouse_() {
  char buttons[std::size(kMouseVirtualKeys)];
  for (size_t i = 0; i < std::size(kMouseVirtualKeys); ++i) {
    buttons[i] = (GetAsyncKeyState(kMouseVirtualKeys[i]) & kKeyDownBit) ? 1 : 0;
  }

  POINT p{};
  GetCursorPos(&p);

  mouse_.Update(buttons, p.x, p.y);
}

void Input::UpdatePad_() {
  using B = InputPadState::PadButton;
  constexpr SHORT kDeadL = XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE;
  constexpr SHORT kDeadR = XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE;
  constexpr BYTE kTrigT = XINPUT_GAMEPAD_TRIGGER_THRESHOLD;

  for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
    XINPUT_STATE state{};
    const DWORD res = XInputGetState(i, &state);
    const bool connected = (res == ERROR_SUCCESS);

    std::array<bool, static_cast<size_t>(B::Count)> buttons{};
    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;

    if (connected) {
      const auto &g = state.Gamepad;

      FillButtonsFromXInput(g.wButtons, buttons);

      lx = NormalizeStick(g.sThumbLX, kDeadL);
      ly = NormalizeStick(g.sThumbLY, kDeadL);
      rx = NormalizeStick(g.sThumbRX, kDeadR);
      ry = NormalizeStick(g.sThumbRY, kDeadR);

      lt = NormalizeTrigger(g.bLeftTrigger, kTrigT);
      rt = NormalizeTrigger(g.bRightTrigger, kTrigT);
    }

    pads_[i].Update(buttons, lx, ly, rx, ry, lt, rt, connected);
  }
}

} // namespace Engine