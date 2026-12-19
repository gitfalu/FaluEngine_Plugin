#include "FaluEngine/InputManager.h"

#include "FaluEngine/EventBus.h"
#include "Logger.h"

#include <algorithm>
#include <cmath>

#ifdef _WIN32
	#ifndef WIN32_LEAN_AND_MEAN
	#define WIN32_LEAN_AND_MEAN
	#endif
	#ifndef NOMINMAX
	#define NOMINMAX
	#endif
	#include <Windows.h>
	#include <Xinput.h>
	#pragma comment(lib,"xinput.lib")
#endif

namespace FaluEngine {

	InputManager& InputManager::get()
	{
		static InputManager instance;
		return instance;
	}

	void InputManager::update()
	{
		m_prevKeyState = m_keyState;
		m_prevMouseState = m_mouseState;

		m_mouseDelta = m_mousePos - m_prevMousePos;
		m_prevMousePos = m_mousePos;
		m_scrollDelta = 0.0f;
		// 現在時刻を取得して前フレームとの時間の差分を計算
		const auto now = std::chrono::steady_clock::now();
		float dt = 0.0f;
		if (m_lastUpdate.time_since_epoch().count() != 0)
			dt = std::min(std::chrono::duration<float>(now - m_lastUpdate).count(), 0.25f);
		m_lastUpdate = now;
		pollGamepad(dt); // ゲームパッドの
	}

	namespace
	{
		float applyDeadZone(float value, float deadzone, float maxValue)
		{
			//-入力値を絶対値に変換し入力として認められる範囲を超えているかを確認
			const float mag = std::abs(value);
			if (mag <= deadzone) return 0.0f;
			//-入力値の最大値が1.0になるように1.0を最低値保障として置く
			const float scaled = std::min((mag - deadzone) / (maxValue - deadzone), 1.0f);
			return value < 0.0f ? -scaled : scaled; // 純粋な入力値の符号を適用する
		}
	}

	void InputManager::pollGamepad(float deltaTime)
	{
		m_prevPad = m_pad; // 前フレームの状態を保持

#ifdef _WIN32
		// 現在時間を取得し未接続のXInputへ接続する場合の接続回数の制限を設ける
		const auto now = std::chrono::steady_clock::now();
		const bool shouldPoll = m_pad.connected ||
			std::chrono::duration<float>(now - m_lastPadPoll).count() >= 1.0f;

		if (shouldPoll)
		{
			m_lastPadPoll = now;
			XINPUT_STATE state = {};
			if (XInputGetState(0, &state) == ERROR_SUCCESS)
			{
				const XINPUT_GAMEPAD gp = state.Gamepad;
				m_pad.connected = true;
				// 入力されたボタン情報を更新
				m_pad.buttons = gp.wButtons;
				// 左右のスティック入力値をデッドゾーンをもとに入力として受け取れる値に変換
				m_pad.leftStick = {
					applyDeadZone(gp.sThumbLX,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE,32767.0f),
					applyDeadZone(gp.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE,32767.0f),
				};
				m_pad.rightStick = {
					applyDeadZone(gp.sThumbRX,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE,32767.0f),
					applyDeadZone(gp.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE,32767.0f),
				};
				// トリガーの値をデッドゾーンをもとに正規の値にする
				m_pad.leftTrigger = applyDeadZone(gp.bLeftTrigger, XINPUT_GAMEPAD_TRIGGER_THRESHOLD, 255.0f);
				m_pad.rightTrigger = applyDeadZone(gp.bRightTrigger, XINPUT_GAMEPAD_TRIGGER_THRESHOLD, 255.0f);
			}
			else
			{// 
				m_pad = GamepadState{};
			}
		}
#endif
		//===== UI操作へ変換 ======
		m_padNav = UINavInput{};
		if (!m_pad.connected) { m_heldDirX = m_heldDirY = 0; return; }

		int dx = 0, dy = 0;
		if (isGamepadButtonDown(GamepadButton::DPadLeft)) dx -= 1;
		if (isGamepadButtonDown(GamepadButton::DPadRight)) dx += 1;
		if (isGamepadButtonDown(GamepadButton::DPadDown)) dy -= 1;
		if (isGamepadButtonDown(GamepadButton::DPadUp)) dy += 1;
		if (dx == 0 && dy == 0)
		{
			constexpr float kStickThreshold = 0.6f;
			const glm::vec2 st = m_pad.leftStick;
			if (std::abs(st.x) > kStickThreshold && std::abs(st.x) >= std::abs(st.y)) dx = st.x > 0.0f ? 1 : -1;
			else if (std::abs(st.y) > kStickThreshold) dy = st.y > 0.0f ? 1 : -1;
		}

		constexpr float kRepeatDelay = 0.4f;
		constexpr float kRepeatInterval = 0.12f;
		// 
		if (dx != m_heldDirX || dy != m_heldDirY)
		{
			m_heldDirX = dx; m_heldDirY = dy;
			m_repeatTimer = kRepeatDelay;
			m_padNav.dirX = dx; m_padNav.dirY = dy;
		}
		else if (dx != 0 || dy != 0)
		{
			m_repeatTimer -= deltaTime;
			if (m_repeatTimer <= 0.0f)
			{
				m_repeatTimer = kRepeatInterval;
				m_padNav.dirX = dx; m_padNav.dirY = dy;
			}
		}

		m_padNav.next = isGamepadButtonPressed(GamepadButton::RightShoulder);
		m_padNav.prev = isGamepadButtonPressed(GamepadButton::LeftShoulder);
		m_padNav.submitPressed = isGamepadButtonPressed(GamepadButton::A);
		m_padNav.submitDown = isGamepadButtonDown(GamepadButton::A);
	}

	/*
	 * キー状態
	 */
	bool InputManager::isKeyDown(Key key) const noexcept
	{
		return m_keyState[static_cast<uint16_t>(key)];
	}
	bool InputManager::isKeyPressed(Key key) const noexcept
	{
		auto k = static_cast<uint16_t>(key);
		return m_keyState[k] && !m_prevKeyState[k];
	}
	bool InputManager::isKeyReleased(Key key) const noexcept
	{
		auto k = static_cast<uint16_t>(key);
		return !m_keyState[k] && m_prevKeyState[k];
	}

	/*
	* マウス状態
	*/
	bool InputManager::isMouseButtonDown(MouseButton btn) const noexcept
	{
		return m_mouseState[static_cast<uint8_t>(btn)];
	}
	bool InputManager::isMouseButtonPressed(MouseButton btn) const noexcept
	{
		auto b = static_cast<uint8_t>(btn);
		return m_mouseState[b] && !m_prevMouseState[b];
	}
	bool InputManager::isMouseButtonReleased(MouseButton btn) const noexcept
	{
		auto b = static_cast<uint8_t>(btn);
		return !m_mouseState[b] && m_prevMouseState[b];
	}

	UINavInput InputManager::pollUINavInput() const
	{
		UINavInput in;
		if (!m_uiInputEnabled) return in;

		if (isKeyPressed(Key::Right)) in.dirX += 1;
		if (isKeyPressed(Key::Left)) in.dirX -= 1;
		if (isKeyPressed(Key::Up)) in.dirY += 1;
		if (isKeyPressed(Key::Down)) in.dirY -= 1;

		if (isKeyPressed(Key::Tab))
		{
			if (isKeyDown(Key::Shift)) in.prev = true; else in.next = true;
		}

		in.submitPressed = isKeyPressed(Key::Enter) || isKeyPressed(Key::Space);
		in.submitDown = isKeyDown(Key::Enter) || isKeyDown(Key::Space);

		// ゲームパッド接続時の入力合成を行う
		in.dirX = std::clamp(in.dirX + m_padNav.dirX, -1, 1);
		in.dirY = std::clamp(in.dirY + m_padNav.dirY, -1, 1);
		in.next = in.next || m_padNav.next;
		in.prev = in.prev || m_padNav.prev;
		in.submitPressed = in.submitPressed || m_padNav.submitPressed;
		in.submitDown = in.submitDown || m_padNav.submitDown;

		return in;
	}

	/**
	* Win32からの通知
	*/
	void InputManager::onKeyDown(uint16_t vkCode, bool repeat)
	{
		if (vkCode >= KEY_COUNT) return;
		m_keyState[vkCode] = true;
		EventBus::get().publish(KeyPressedEvent{
			static_cast<Key>(vkCode),repeat
			});
	}

	void InputManager::onKeyup(uint16_t vkCode)
	{
		if (vkCode >= KEY_COUNT) return;
		m_keyState[vkCode] = false;
		EventBus::get().publish(KeyReleasedEvent{
			static_cast<Key>(vkCode) });
	}

	void InputManager::onMouseMove(float x, float y)
	{
		if (m_firstMouse) {
			m_mousePos = { x,y };
			m_prevMousePos = { x,y };
			m_firstMouse = false;
		}

		m_mousePos = { x,y };
		EventBus::get().publish(MouseMovedEvent{
			x,y,m_mouseDelta.x,m_mouseDelta.y });
	}

	void InputManager::onMouseButtonDown(MouseButton btn)
	{
		m_mouseState[static_cast<uint8_t>(btn)] = true;
		EventBus::get().publish(MouseButtonPressedEvent{ btn });
	}

	void InputManager::onMouseButtonUp(MouseButton btn)
	{
		m_mouseState[static_cast<uint8_t>(btn)] = false;
		EventBus::get().publish(MouseButtonReleasedEvent{ btn });
	}

	void InputManager::onMouseScroll(float delta)
	{
		m_scrollDelta = delta;
		EventBus::get().publish(MouseScrolledEvent{ delta });
	}
}
