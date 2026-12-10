#pragma once

namespace Engine { class Input; }

/// <summary>
/// メニュー・演出で使う決定・選択の入力（全シーン共通のキー割り当て）
/// </summary>
namespace MenuInput {

/// <summary>
/// 決定（スペース・パッドの A）。シーンの切り替え中は false
/// </summary>
bool IsDecideTriggered(Engine::Input *input);

/// <summary>
/// 演出を飛ばす長押しの入力を押している間（スペース・パッドの A・Start）
/// </summary>
bool IsSkipHeld(Engine::Input *input);

/// <summary>
/// ポーズを開く（Esc・パッドの Start）。シーンの切り替え中は false
/// </summary>
bool IsPauseTriggered(Engine::Input *input);

/// <summary>
/// 戻る（Esc・パッドの Start・B）。シーンの切り替え中は false
/// </summary>
bool IsBackTriggered(Engine::Input *input);

/// <summary>
/// 上（W・↑・十字キー上）
/// </summary>
bool IsUpTriggered(Engine::Input *input);

/// <summary>
/// 下（S・↓・十字キー下）
/// </summary>
bool IsDownTriggered(Engine::Input *input);

/// <summary>
/// 左（A・←・十字キー左）
/// </summary>
bool IsLeftTriggered(Engine::Input *input);

/// <summary>
/// 右（D・→・十字キー右）
/// </summary>
bool IsRightTriggered(Engine::Input *input);

} // namespace MenuInput
