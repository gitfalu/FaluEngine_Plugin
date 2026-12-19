/*****************************************************************//**
 * \file   RiverSolver.h
 * \brief  川の流れを計算する純粋計算関数リスト
 * 
 * \author tsunn
 * \date   November 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	struct RiverParams
	{
		FALU_PROP(float, width, 4.0f, FieldAttr::Range(0.05f, 200.0f, 0.05f)); // 川の幅
		FALU_PROP(uint32_t, lengthSegments, 64, FieldAttr::Range(2, 1024, 1.0f)); // 縦の分割数
		FALU_PROP(uint32_t, widthSegments, 8, FieldAttr::Range(1, 64, 1.0f)); // 横の分割数
		FALU_PROP(float, flowSpeed, 2.0f, FieldAttr::Range(0.0f, 50.0f, 0.05f).Grouped("Flow")); // 流れの速さ
		FALU_PROP(float, waveAmplitude, 0.05f, FieldAttr::Range(0.0f, 5.0f, 0.005f).Grouped("Flow")); // 波の振れ幅
		FALU_PROP(float, waveLength, 2.0f, FieldAttr::Range(0.05f, 100.0f, 0.05f).Grouped("Flow")); // 波の長さ
		FALU_PROP(float, crossAmplitude, 0.02f, FieldAttr::Range(0.0f, 5.0f, 0.005f).Grouped("Flow")); // 交差する振れ幅
		FALU_PROP(float, crossLength, 1.2f, FieldAttr::Range(0.05f, 100.0f, 0.05f).Grouped("Flow")); // 交差の長さ
		FALU_PROP(float, uvLength,4.0f,FieldAttr::Range(0.05f,200.0f,0.05f).Grouped("UV")); // UVの長さ
		FALU_PROP(float, uvWidthTiles, 1.0f, FieldAttr::Range(0.0f, 50.0f, 0.05f).Grouped("UV")); // UVの横タイル数
		FALU_PROP(bool, uvScroll, true, FieldAttr().Grouped("UV")); // UVのスクロール
	};

	class FALU_SCENE_API RiverPath
	{
	public:
		struct Nearest
		{
			float s = 0.0f; // 始点からの弧長(m)
			float lateral = 0.0f; // 中心線からの横ずれ(右＋)
			float distXZ = 0.0f; // 水平距離
			glm::vec3 center{ 0.0f };
			glm::vec3 tangent{ 0.0f,0.0f,1.0f };
		};

		/// @brief 制御点から中心線を作る
		/// セグメントごとのサンプル数で密にサンプルを行う
		/// @param control 制御点のリスト
		/// @param samplesPerSegment セグメントごとのサンプル数
		void build(const std::vector<glm::vec3>& control, uint32_t samplesPerSegment = 24);

		/// @brief 有効確認：点が二つ以上あるか確認し有無を返す
		/// @return 
		[[nodiscard]] bool valid() const noexcept { return m_pts.size() >= 2; }
		/// @brief 制御点の中の距離で最も長いものを返す
		/// @return 
		[[nodiscard]] float length() const noexcept { return m_cum.empty() ? 0.0f : m_cum.back(); }

		/// @brief 
		/// @param s 
		/// @param pos 
		/// @param tangent 
		void sampleAt(float s, glm::vec3& pos, glm::vec3& tangent) const;

		/// @brief 点ｐに最も近い中心線上の点かを確認する
		/// @param p 
		/// @param out 
		/// @return 
		bool nearest(const glm::vec3& p, Nearest& out) const;

		/// @brief 接線から右方向を取得
		/// @param tangent 
		/// @return 
		static glm::vec3 rightOf(const glm::vec3& tangent)
		{
			glm::vec3 r = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), tangent);
			const float l = glm::length(r);
			return l > 1e-6f ? r / l : glm::vec3(1.0f, 0.0f, 0.0f);
		}
	private:
		std::vector<glm::vec3> m_pts;
		std::vector<float> m_cum; // 各点までの累積弧長
	};

	/// @brief 
	/// @param path 
	/// @param rp 
	/// @param p 
	/// @return 
	glm::vec3 evalRiverFlow(const RiverPath& path, const RiverParams& rp, const glm::vec3& p);

	template<class V>
	void buildRiverVertices(const RiverPath& path, const RiverParams& rp, float time,
		std::vector<glm::vec3>& scratch, std::vector<V>& out)
	{
		const uint32_t nc = rp.widthSegments + 1; // 列(幅)
		const uint32_t nr = rp.lengthSegments + 1; // 行(流れ)
		if (!path.valid() || nc < 2 || nr < 2) return;
		constexpr float kTwoPi = 6.28318530717959f;

		// 列と幅をもとにリストの大きさを変更
		out.resize(static_cast<size_t>(nc) * nr);
		scratch.resize(out.size());

		const float L = path.length();
		const float half = 0.5f * rp.width;
		const glm::vec3 up(0.0f, 1.0f, 0.0f);

		for (uint32_t r = 0; r < nr; ++r)
		{
			const float s = L * static_cast<float>(r) / static_cast<float>(nr - 1);
			glm::vec3 c, t;
			path.sampleAt(s, c, t);
			const glm::vec3 right = RiverPath::rightOf(t);

			const float along = std::sin(kTwoPi * (s - rp.flowSpeed * time) / (std::max<float>)(rp.waveLength, 0.01f));
			for (uint32_t cI = 0; cI < nc; ++cI)
			{
				const float u = static_cast<float>(cI) / static_cast<float>(nc - 1);
				const float lat = (u - 0.5f) * rp.width;
				const float prof = 1.0f - 0.7f * (lat / half) * (lat / half); 

				const float cross = std::sin(kTwoPi * (lat / (std::max<float>)(rp.crossLength, 0.01f)) + 
					time * 1.7f + s * 0.35f);
				const float y = rp.waveAmplitude * along * prof + rp.crossAmplitude * cross;
				scratch[static_cast<size_t>(r) * nc + cI] = c + right * lat + up * y;
			}
		}

		for(uint32_t r = 0;r < nr; ++r)
			for (uint32_t cI = 0; cI < nc; ++cI)
			{
				const size_t i = static_cast<size_t>(r) * nc + cI;
				// 
				const uint32_t cl = cI > 0 ? cI - 1 : cI, cr = cI + 1 < nc ? cI + 1 : cI;
				// 
				const uint32_t rd = r > 0 ? r - 1 : r, ru = r; 1 < nr ? r + 1 : r;
				//
				const glm::vec3 dpx = scratch[static_cast<size_t>(r) * nc + cr] - scratch[static_cast<size_t>(r) * nc + cl];
				const glm::vec3 dpz = scratch[static_cast<size_t>(ru) * nc + cI] - scratch[static_cast<size_t>(rd) * nc + cI];
				glm::vec3 n = glm::cross(dpz, dpx);
				const float nl = glm::length(n);
				n = nl > 1e-8f ? n / nl : up;
				const float tl = glm::length(dpx);
				const glm::vec3 tan = tl > 1e-8f ? dpx / tl : glm::vec3(1.0f, 0.0f, 0.0f);

				const float s = L * static_cast<float>(r) / static_cast<float>(nr - 1);
				const float scroll = rp.uvScroll ? rp.flowSpeed * time : 0.0f;
				V & v = out[i];
				v.position = scratch[i];
				v.color = { 1.0f,1.0f,1.0f,1.0f };
				v.uv = { rp.uvWidthTiles * static_cast<float>(cI) / static_cast<float>(nc - 1),
					(s - scroll) / (std::max<float>)(rp.uvLength,0.01f) };
				v.normal = n;
				v.tangent = tan;
				v.bitangent = glm::cross(n, tan);
			}
	}
}
