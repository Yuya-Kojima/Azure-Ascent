#include "Core/WindowSystem.h"
#include "Debug/ImGuiManager.h"

#ifdef USE_IMGUI

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd,
                                                             UINT msg,
                                                             WPARAM wParam,
                                                             LPARAM lParam);
#endif // USE_IMGUI

namespace Engine {

LRESULT WindowSystem::WindowProc(HWND hwnd, UINT msg, WPARAM wparam,
                                 LPARAM lparam) {
#ifdef USE_IMGUI

  if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
    return true;
  }

#endif // USE_IMGUI

  // メッセージに応じてゲーム固有の処理を行う
  switch (msg) {
    // ウィンドウが破壊された

  case WM_DESTROY:
    // osに対して、アプリの終了を伝える
    PostQuitMessage(0);
    return 0;
  }

  // 標準のメッセージ処理を行う
  return DefWindowProc(hwnd, msg, wparam, lparam);
}

void WindowSystem::Initialize() {
  HRESULT hr = CoInitializeEx(0, COINIT_MULTITHREADED);

  // ウィンドウプロシージャ
  wc_.lpfnWndProc = WindowProc;

  // ウィンドウクラス名
  wc_.lpszClassName = L"CG2WindowClass";

  // インスタンスハンドル
  wc_.hInstance = GetModuleHandle(nullptr);

  // カーソル
  wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);

  // ウィンドウクラスを登録する
  RegisterClass(&wc_);

  // 出力ウィンドウへの文字出力
  OutputDebugStringA("Hello,DirectX!\n");

  // ウィンドウサイズを表す構造体にクライアント領域を入れる
  RECT wrc = {0, 0, kClientWidth, kClientHeight};

  // クライアント領域をもとに実際のサイズにwrcを変更してもらう
  AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, false);

  // ウィンドウの生成
  hwnd_ = CreateWindow(

      wc_.lpszClassName,    // 利用するクラス名
      L"Azure Ascent",      // タイトルバーの文字
      WS_OVERLAPPEDWINDOW,  // よく見るウィンドウスタイル
      CW_USEDEFAULT,        // 表示X座標
      CW_USEDEFAULT,        // 表示Y座標
      wrc.right - wrc.left, // ウィンドウ横幅
      wrc.bottom - wrc.top, // ウィンドウ縦幅
      nullptr,              // 親ウィンドウハンドル
      nullptr,              // メニューハンドル
      wc_.hInstance,        // インスタンスハンドル
      nullptr);             // オプション

  // ウィンドウを表示する
  ShowWindow(hwnd_, SW_SHOW);

  // システムタイマーの分解能を上げる
  timeBeginPeriod(1);
}

void WindowSystem::Update() {}

void WindowSystem::Finalize() {
  CloseWindow(hwnd_);

  CoUninitialize();
}

bool WindowSystem::ProcessMessage() {
  MSG msg{};

  // キューに溜まっているすべてのメッセージを1フレームで処理する（標準的なゲームループ）
  while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);

    if (msg.message == WM_QUIT) {
      return true;
    }
  }

  return false;
}

} // namespace Engine
