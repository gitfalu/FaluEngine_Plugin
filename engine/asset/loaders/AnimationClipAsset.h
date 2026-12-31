/*****************************************************************//**
 * \file   AnimationClipAsset.h
 * \brief  アニメーションクリップアセット：ファイルとクリップを紐づけることを目的としている
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "asset/AssetManager.h"
#include <FaluEngine/EngineExport.h>
#include <string>

namespace FaluEngine
{
	/// @brief 独立したアニメーションクリップアセット
	struct FALU_GRAPHICS_API AnimationClipAsset : public Asset
	{
		std::string sourcePath;
		std::string clipName;
	};
	/// @brief 
	/// @return 
	FALU_GRAPHICS_API void registerAnimationClipLoader();

	/// @brief モデル内の全クリップを同じフォルダの.fanimとして書き出す
	/// @param sourceAssetPath 
	/// @return 
	FALU_GRAPHICS_API int extractAnimationClips(const std::string& sourceAssetPath);
}
