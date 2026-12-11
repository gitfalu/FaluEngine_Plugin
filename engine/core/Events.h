#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace FaluEngine
{

	//======= ウィンドウ系イベント =======
	struct WindowResizeEvent {
		uint32_t width;
		uint32_t height;
	};

	struct WindowCloseEvent {};

	struct WindowFocusEvent {
		bool focused; // true : フォーカス取得 , false : フォーカス喪失
	};
	/// @brief エクスプローラーからのD&D検知
	struct FilesDroppedEvent
	{
		std::vector<std::filesystem::path> paths;
		float screenX = 0.0f; // ドロップ位置　X
		float screenY = 0.0f; // ドロップ位置　Y
	};

	//======= アプリ系イベント ========
	struct AppUpdateEvent {
		float deltaTime;
	};

	struct AppRenderEvent {};

	
}// namespace FaluEngine
