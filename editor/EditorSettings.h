#pragma once 

#include <string>

namespace Editor
{
	class EditorSettings
	{
	public:
		static EditorSettings& get();

		void load();
		void save() const;

		[[nodiscard]] const std::string& getClaudeApiKey() const noexcept { return m_claudeApiKey; }

		void setClaudeApiKey(std::string key) { m_claudeApiKey = std::move(key); }

		[[nodiscard]] const std::string& getClaudeModel() const noexcept { return m_claudeModel; }

		void setClaudeModel(std::string model) { m_claudeModel = std::move(model); }

		[[nodiscard]] const std::string& getLanguage() const noexcept { return m_language; }

		void setLanguage(std::string language) { m_language = std::move(language); }

		[[nodiscard]] int getGameViewPreset() const noexcept { return m_gameViewPreset; }
		[[nodiscard]] int getGameViewCustomWidth() const noexcept { return m_gameViewCustomWidth; }
		[[nodiscard]] int getGameViewCustomHeight() const noexcept { return m_gameViewCustomHeight; }
		
		/// @brief サイズのプリセット選択を設定
		/// @param preset 
		void setGameViewPreset(int preset) { m_gameViewPreset = preset; }
		/// @brief カスタムのGameViewのサイズを設定
		/// @param w 幅
		/// @param h 縦
		void setGameViewCustomSize(int w, int h) { m_gameViewCustomWidth = w; m_gameViewCustomHeight = h; }

	private:
		EditorSettings() = default;

		std::string m_claudeApiKey;
		std::string m_claudeModel = "claude-sonnet-4-6";
		std::string m_language = "ja";
		int m_gameViewPreset = 1; // 16:9
		int m_gameViewCustomWidth = 1920;
		int m_gameViewCustomHeight = 1080;
	};
}
