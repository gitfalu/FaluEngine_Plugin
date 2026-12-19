/*****************************************************************//**
 * \file   ProfilerPanel.h
 * \brief  エディタにおける動作の不可箇所を視覚化するためのデバッグパネル
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once

namespace Editor
{
	class ProfilerPanel
	{
	public:
		/// @brief プロファイリング内容を描画する
		/// @param open 
		void draw(bool* open);

	private:
		/// @brief フレームに置けるプロファイリング内容のグラフ表示
		void drawFrameGraphs();
		/// @brief プロファイリング状況のタイムライン
		void drawTimeline();
		/// @brief ＣＰＵのプロファイリング
		void drawCpuTable();
		/// @brief GPUのプロファイリング
		void drawGpuTable();

		float m_targetMs = 16.667f;
		int m_selecredScope = -1;
	};
}
