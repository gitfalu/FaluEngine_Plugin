#pragma once

#include "FaluEngine/Camera.h"
#include <glm/glm.hpp>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine {
	class FALU_SCENE_API CameraController {
	public:
		explicit CameraController(Camera& camera) : m_camera(camera){}

		void onUpdate(float deltaTime);
		void onMouseButtonDown(int button);
		void onMouseButtonUp(int button);
		void onMouseScroll(float delta);
		void focusOn(const glm::vec3& target, float distance = 5.0f);
		void resetMouseState();

		/// @brief 右ドラッグ中か
		/// @return 
		[[nodiscard]] bool isRightHeld() const noexcept { return m_rightDown; }

		void setViewRect(float x, float y, float w, float h)
		{
			m_viewX = x; m_viewY = y;
			m_viewW = w; m_viewH = h;
		}

		static constexpr float kMinMoveSpeed = 0.1f;
		static constexpr float kMaxMoveSpeed = 100.0f;

		float moveSpeed = 5.0f;
		float rotSpeed = 0.15f;
		float panSpeed = 0.005f;
		float zoomSpeed = 0.5f;
		float sprintMult = 2.0f;

	private:
		Camera& m_camera;

		// マウスボタン
		bool m_rightDown = false;
		bool m_middleDown = false;
		bool m_altDown = false;
		bool  m_isOrbiting = false;
		
		//-カーソルロック
		bool m_cursorLocked = false;
		int m_lockedCursorX = 0;
		int m_lockedCursorY = 0;
		int m_anchorX = 0; // ドラッグ中にカーソルを戻す位置
		int m_anchorY = 0;

		// オービット
		glm::vec3 m_orbitTarget = { 0.0f,0.0f,0.0f };
		float m_orbitDistance = 5.0f;
		float m_orbitYaw = 90.0f;
		float m_orbitPitch = 20.0f;

		//-SceneViewの矩形
		float m_viewX = 0.0f, m_viewY = 0.0f;
		float m_viewW = 1280.0f, m_viewH = 720.0f;

		void updateOrbitCamera();
		void updateDrag();
		void applyDrag(float dx, float dy);
		void lockCursor();
		void unlockCursor();
	};
}
