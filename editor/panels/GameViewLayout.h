/*****************************************************************//**
 * \file   GameViewLayout.h
 * \brief  GameViewのアスペクト比を固定する
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace Editor
{
	enum class GameViewKind
	{
		Free, // パネル全体に表示
		Aspect, // 比率を固定
		Fixed, // 解像度を固定
	};

	struct GameViewPreset
	{
		const char* label;
		GameViewKind kind;
		int a; // Aspect比の分子
		int b; // Aspect比の分母
	};

	inline constexpr GameViewPreset kGameViewPresets[] = {
		{ "Free Aspect",			GameViewKind::Free,   0,    0    },
		{ "16:9",					GameViewKind::Aspect, 16,   9    },
		{ "16:10",					GameViewKind::Aspect, 16,   10   },
		{ "4:3",					GameViewKind::Aspect, 4,    3    },
		{ "21:9",					GameViewKind::Aspect, 21,   9    },
		{ "9:16 (Portrait)",		GameViewKind::Aspect, 9,    16   },
		{ "1280 x 720",				GameViewKind::Fixed,  1280, 720  },
		{ "1920 x 1080",			GameViewKind::Fixed,  1920, 1080 },
		{ "2560 x 1440",			GameViewKind::Fixed,  2560, 1440 },
		{ "3840 x 2160",			GameViewKind::Fixed,  3840, 2160 },
		{ "1080 x 1920 (Portrait)",	GameViewKind::Fixed,  1080, 1920 },
		{ "Custom Resolution",		GameViewKind::Fixed,  0,    0    }, // 幅/高さは設定値を使う
	};

	inline constexpr int kGameViewPresetCount = static_cast<int>(std::size(kGameViewPresets));
	inline constexpr int kGameViewCustomPreset = kGameViewPresetCount - 1;
	inline constexpr int kGameViewDefaultPreset = 1; // 16 : 9

	struct GameViewLayout
	{
		uint32_t renderWidth = 1;
		uint32_t renderHeight = 1;
		float displayWidth = 1.0f; // パネル内の表示サイズ
		float displayHeight = 1.0f; 
		float offsetX = 0.0f; // 表示領域の左上基準の位置
		float offsetY = 0.0f;
		float scale = 1.0f; // 表示サイズ
	};

	/// @brief GameViewのレイアウトを計算し変数に設定
	/// @param availW 
	/// @param availH 
	/// @param preset 
	/// @param customW 
	/// @param customH 
	/// @return 
	inline GameViewLayout computeGameViewLayout(float availW, float availH, int preset, int customW, int customH)
	{
		availW = (std::max)(availW, 1.0f);
		availH = (std::max)(availH, 1.0f);
		preset = std::clamp(preset, 0, kGameViewPresetCount - 1);
		const GameViewPreset& p = kGameViewPresets[preset];

		GameViewLayout out;
		if (p.kind == GameViewKind::Free)
		{
			out.renderWidth = static_cast<uint32_t>(availW);
			out.renderHeight = static_cast<uint32_t>(availH);
			out.renderWidth = (std::max)(out.renderWidth, 1u);
			out.renderHeight = (std::max)(out.renderHeight, 1u);
			out.displayWidth = availW;
			out.displayHeight = availH;
			return out;
		}

		if (p.kind == GameViewKind::Aspect)
		{
			const float ratio = static_cast<float>(p.a) / static_cast<float>(p.b);
			float w = availW;
			float h = availW / ratio;
			if (h > availH) { h = availH; w = availH * ratio; }
			out.renderWidth = (std::max)(static_cast<uint32_t>(std::floor(w)), 1u);
			out.renderHeight = (std::max)(static_cast<uint32_t>(std::floor(h)), 1u);
			out.displayWidth = static_cast<float>(out.renderWidth);
			out.displayHeight = static_cast<float>(out.renderHeight);
		}
		else // Fixed
		{
			int w = p.a, h = p.b;
			if (preset == kGameViewCustomPreset) { w = customW; h = customH; }
			w = std::clamp(w, 16, 8192);
			h = std::clamp(h, 16, 8192);
			out.renderWidth = static_cast<uint32_t>(w);
			out.renderHeight = static_cast<uint32_t>(h);
			out.scale = (std::min)(availW / static_cast<float>(w), availH / static_cast<float>(h));
			out.displayWidth = static_cast<float>(w) * out.scale;
			out.displayHeight = static_cast<float>(h) * out.scale;
		}
		// 領域の中央に配置
		out.offsetX = std::floor((std::max)(availW - out.displayWidth, 0.0f) * 0.5f);
		out.offsetY = std::floor((std::max)(availH - out.displayHeight, 0.0f) * 0.5f);
		return out;
	}
}
