/*****************************************************************//**
 * \file   RenderGraph.h
 * \brief  描画パスとパスが読み書きするリソースを宣言して実行するグラフ
 * 依存関係を事前に登録し、描画を切り分けて無駄な処理をそぎ落とす
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/EngineExport.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace FaluEngine {
	struct RGHandle
	{
		uint8_t index = 0xFF;
		[[nodiscard]] bool isValid() const noexcept { return index != 0xFF; }
	};

	class FALU_GRAPHICS_API RenderGraph
	{
	public:
		static constexpr std::size_t kMaxResources = 32;

		class FALU_GRAPHICS_API Builder
		{
		public:
			Builder(RenderGraph& graph, std::size_t pass) : m_graph(graph), m_pass(pass) {}
			Builder& read(RGHandle h);
			Builder& write(RGHandle h);
			/// @brief 出力が使用されていなくても必ず実行する関数
			/// @return 
			Builder& sideEffect();

		private:
			RenderGraph& m_graph;
			std::size_t m_pass;
		};

		struct Lifetime { int first = -1; int last = -1; };

		void reset();
		/// @brief 
		/// @param name 
		/// @param hasCOntents 
		/// @return 
		[[nodiscard]] RGHandle importResource(const char* name, bool hasCOntents);
		/// @brief グラフの外で使用する最終出力
		/// @param h 
		void markOutput(RGHandle h);

		Builder addPass(const char* name, std::function<void()> execute);

		[[nodiscard]] bool compile();
		void execute() const;

		[[nodiscard]] const std::string& error() const noexcept { return m_error; }
		[[nodiscard]] std::size_t passCount() const noexcept { return m_passes.size(); }
		[[nodiscard]] const char* passName(std::size_t i) const { return m_passes[i].name; }
		[[nodiscard]] bool isCulled(std::size_t i) const { return m_passes[i].culled; }
		[[nodiscard]] Lifetime lifetime(RGHandle h) const { return m_resources[h.index].lifetime; }

	private:
		struct Resource
		{
			const char* name;
			bool hasContents;
			Lifetime lifetime;
		};

		struct Pass
		{
			const char* name;
			std::function<void()> execute;
			uint32_t reads = 0;
			uint32_t writes = 0;
			bool sideEffect = false;
			bool culled = false;
		};

		[[nodiscard]] uint32_t bitOf(RGHandle h);

		std::vector<Resource> m_resources;
		std::vector<Pass> m_passes;
		uint32_t m_outputs = 0;
		bool m_compiled = false;
		bool m_invalidHandle = false;
		std::string m_error;
	};

} // namespace FaluEngine
