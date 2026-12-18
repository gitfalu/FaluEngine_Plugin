#pragma once
#include <FaluEngine/EngineExport.h>
#include "FaluEngine/Input.h"
#include <array>
#include <chrono>
#include <glm/glm.hpp>

namespace FaluEngine {
	struct UINavInput
	{
		int dirX = 0;
		int dirY = 0;
		bool next = false;
		bool prev = false;
		bool submitPressed = false;
		bool submitDown = false;
	};

	class FALU_CORE_API InputManager {
	public:
		static InputManager& get();

		void update();

		[[nodiscard]] bool isKeyDown(Key key) const noexcept;
		[[nodiscard]] bool isKeyPressed(Key key) const noexcept;
		[[nodiscard]] bool isKeyReleased(Key key) const noexcept;

		[[nodiscard]] bool isMouseButtonDown(MouseButton btn) const noexcept;
		[[nodiscard]] bool isMouseButtonPressed(MouseButton btn) const noexcept;
		[[nodiscard]] bool isMouseButtonReleased(MouseButton btn) const noexcept;

		[[nodiscard]] glm::vec2 getMousePosition() const noexcept { return m_mousePos; }
		[[nodiscard]] glm::vec2 getMouseDelta() const noexcept { return m_mouseDelta; }
		[[nodiscard]] float getScrollDelta() const noexcept { return m_scrollDelta; }

		//========= Gamepad(XInput) ====================
		
		/// @brief 接続確認
		/// @return 
		[[nodiscard]] bool isGamepadConnected() const noexcept { return m_pad.connected; }
		/// @brief ゲームパッドの指定のボタンが押されているか確認する
		/// @param b 
		/// @return 
		[[nodiscard]] bool isGamepadButtonDown(GamepadButton b) const noexcept { return (m_pad.buttons & static_cast<uint16_t>(b)) != 0; }
		/// @brief ゲームパッドの指定のボタンが押された瞬間を確認
		/// @param b 
		/// @return 
		[[nodiscard]] bool isGamepadButtonPressed(GamepadButton b) const noexcept { return isGamepadButtonDown(b) && (m_prevPad.buttons & static_cast<uint16_t>(b)) == 0; }
		/// @brief ゲームパッドの指定のボタンが話された瞬間を確認
		/// @param b 
		/// @return 
		[[nodiscard]] bool isGamepadButtonReleased(GamepadButton b) const noexcept { return !isGamepadButtonDown(b) && (m_prevPad.buttons & static_cast<uint16_t>(b)) != 0; }
		/// @brief ゲームパッドの左スティックの入力値
		/// @return 
		[[nodiscard]] glm::vec2 getGamepadLeftStick() const noexcept { return m_pad.leftStick; }
		/// @brief ゲームパッドの右スティックの入力値
		/// @return 
		[[nodiscard]] glm::vec2 getGamepadRightStick() const noexcept { return m_pad.rightStick; }
		/// @brief ゲームパッドの左トリガーの入力値をトリガー押し込みの深さで取得
		/// @return 
		[[nodiscard]] float getgamepadLeftTrigger() const noexcept { return m_pad.leftTrigger; }
		/// @brief ゲームパッドの右トリガーの入力値をトリガー押し込みの深さで取得
		/// @return 
		[[nodiscard]] float getgamepadRightTrigger() const noexcept { return m_pad.rightTrigger; }

		[[nodiscard]] UINavInput pollUINavInput() const;

		void setUIInputEnabled(bool enabled) noexcept { m_uiInputEnabled = enabled; }
		[[nodiscard]] bool isUIInputEnabled() const noexcept { return m_uiInputEnabled; }

		void onKeyDown(uint16_t vkCode, bool repeat);
		void onKeyup(uint16_t vkCode);
		void onMouseMove(float x, float y);
		void onMouseButtonDown(MouseButton btn);
		void onMouseButtonUp(MouseButton btn);
		void onMouseScroll(float delta);

	private:
		InputManager() = default;

		struct GamepadState
		{
			bool connected = 0;
			uint16_t buttons = 0;
			glm::vec2 leftStick = { 0.0f,0.0f };
			glm::vec2 rightStick = { 0.0f,0.0f };
			float leftTrigger = 0.0f;
			float rightTrigger = 0.0f;
		};

		/// @brief 
		/// @param deltaTime 
		void pollGamepad(float deltaTime);

		static constexpr size_t KEY_COUNT = 256;
		static constexpr size_t MOUSE_COUNT = 3;

		std::array<bool, KEY_COUNT> m_keyState = {};
		std::array<bool, MOUSE_COUNT> m_mouseState = {};

		std::array<bool, KEY_COUNT> m_prevKeyState = {};
		std::array<bool, MOUSE_COUNT> m_prevMouseState = {};

		glm::vec2 m_mousePos = { 0.0f,0.0f };
		glm::vec2 m_prevMousePos = { 0.0f,0.0f };
		glm::vec2 m_mouseDelta = { 0.0f,0.0f };
		float m_scrollDelta = 0.0f;
		bool m_firstMouse = true;
		bool m_uiInputEnabled = true;

		GamepadState m_pad;
		GamepadState m_prevPad;
		UINavInput m_padNav; // ゲームパッドからUI操作を可能にする
		int m_heldDirX = 0, m_heldDirY = 0; // 方向入力などの長押し/継続入力
		float m_repeatTimer = 0.0f;
		std::chrono::steady_clock::time_point m_lastUpdate{};
		std::chrono::steady_clock::time_point m_lastPadPoll{};
	};
}
