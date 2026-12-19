#pragma once 
#include <imgui.h>
#include <cstdint>
#include <entt/entt.hpp>

namespace FaluEngine
{
	class DX11Renderer;
	class Scene;
}

namespace Editor
{
	enum class GizmoMode
	{
		Translate,
		Rotate,
		Scale,
	};

	class SceneViewPanel
	{
	public:
		void beginFrame();
		void drawImage(FaluEngine::DX11Renderer* renderer);

		void drawGizmo(FaluEngine::Scene* scene, 
			entt::entity selected,FaluEngine::DX11Renderer* renderer);
		void drawTerrainBrush(FaluEngine::DX11Renderer* renderer);
		/// @brief グリッドと選択中オブジェクトの強調表示
		/// @param scene 
		/// @param selected 
		/// @param renderer 
		void drawOverlays(FaluEngine::Scene* scene, entt::entity selected, FaluEngine::DX11Renderer* renderer);
		/// @brief 画面上のオブジェクトをクリックにて選択する
		/// @param scene 
		/// @param renderer 
		void handlePicking(FaluEngine::Scene* scene, FaluEngine::DX11Renderer* renderer);

		/// @brief マウス選択によって選択されたオブジェクトを保持する
		/// @param out 
		/// @return 
		bool takePick(entt::entity& out) noexcept
		{
			if (!m_hasPick) return false;
			m_hasPick = false;
			out = m_picked;
			return true;
		}

		void endFrame();

		[[nodiscard]] bool isFocused() const noexcept { return m_focused; }
		[[nodiscard]] float getWindowPosX()const noexcept { return m_windowPos.x; }
		[[nodiscard]] float getWindowPosY()const noexcept { return m_windowPos.y; }
		[[nodiscard]] float getImagePosX() const noexcept { return m_imagePos.x; }
		[[nodiscard]] float getImagePosY() const noexcept { return m_imagePos.y; }
		[[nodiscard]] float getWidth() const noexcept { return m_width; }
		[[nodiscard]] float getHeight() const noexcept { return m_height; }
		[[nodiscard]] GizmoMode getMode() const noexcept { return m_mode; }
		[[nodiscard]] bool isGridVisible() const noexcept { return m_showGrid; }

		void setMode(GizmoMode mode) { m_mode = mode; }

	private:
		float m_width = 1280.0f;
		float m_height = 720.0f;
		bool m_focused = false;
		GizmoMode m_mode = GizmoMode::Translate;

		ImVec2 m_windowPos = { 0.0f,0.0f };
		ImVec2 m_imagePos = { 0.0f,0.0f };
		ImVec2 m_imageSize = { 1280.0f,720.0f };

		bool m_showGrid = false;
		bool m_showHelpers = true;
		bool m_showColliders = true;

		bool m_clickPending = false;
		ImVec2 m_clickStart = { 0.0f,0.0f };
		bool m_hasPick = false;
		entt::entity m_picked = entt::null;
	};
}