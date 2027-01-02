/*****************************************************************//**
 * \file   PropertyLayout.h
 * \brief  Inspectorの共通レイアウト
 * 
 * \author tsunn
 * \date   January 2027
 *********************************************************************/
#pragma once

namespace Editor::PropertyLayout
{
	/// @brief ラベルう列を描画し、次の入力欄を同じ行の右側に置く
	/// @param label 
	/// @param tooltip 
	/// @param modified 
	/// @param trailing 
	void label(const char* label, const char* tooltip = nullptr, bool modified = false, float trailing = 0.0f);

	/// @brief 直前までにラベルが右クリックされたかを取り出す
	/// @return 
	bool takeContextRequest();
}
