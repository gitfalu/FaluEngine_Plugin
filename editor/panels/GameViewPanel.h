#pragma once
#include <imgui.h>
#include <glm/glm.hpp>

namespace FaluEngine
{
	class DX11Renderer;
	class Scene;
}

namespace Editor
{
	/// @brief ゲーム画面をプレビューするためのパネル
	class GameViewPanel
	{
	public:
		void beginFrame();
		void drawImage(FaluEngine::DX11Renderer* renderer);

		/// @brief ゲームビューの大きさを取得する
		/// @return 
		[[nodiscard]] float getWidth() const noexcept { return m_width; }
		[[nodiscard]] float getHeight() const noexcept { return m_height; }

		/// @brief 画面の位置を取得する
		/// @return 
		[[nodiscard]] glm::vec2 getScreenPos() const noexcept { return m_screenPos; }
		/// @brief マウスの位置をゲームビュー内のピクセル座標で取得する
		/// @return 
		[[nodiscard]] glm::vec2 getLocalMousePos() const noexcept { return m_localMousePos; }
	private:
		void drawToolbar();

		static constexpr float kToolbarHeightExtra = 6.0f;

		float m_width = 1280.0f;
		float m_height = 720.0f;
		// 拡大倍率
		float m_scale = 1.0f;

		glm::vec2 m_screenPos = { 0.0f,0.0f };
		glm::vec2 m_imageSize = { 1280.0f,720.0f };
		// 
		glm::vec2 m_areaMin = { 0.0f,0.0f };
		glm::vec2 m_areaMax = { 0.0f,0.0f };
		glm::vec2 m_localMousePos = { -1.0f,-1.0f };

		// 設定読み込み
		bool m_settingsLoaded = false;
		// プリセット番号
		int m_preset = 1;
		// 自由設定ウィンドウのサイズ
		int m_customWidth = 1920;
		int m_customHeight = 1080;
	};
}
