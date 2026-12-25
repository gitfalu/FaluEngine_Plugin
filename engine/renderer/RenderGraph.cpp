#include "RenderGraph.h"
#include <utility>

namespace FaluEngine 
{
	void RenderGraph::reset()
	{
		m_resources.clear();
		m_passes.clear();
		m_outputs = 0;
		m_compiled = false;
		m_invalidHandle = false;
		m_error.clear();
	}

	RGHandle RenderGraph::importResource(const char* name, bool hasContents)
	{
		if (m_resources.size() >= kMaxResources)
		{
			m_invalidHandle = true;
			return {};
		}

		m_resources.push_back({ name,hasContents,{} });
		return { static_cast<uint8_t>(m_resources.size() - 1) };
	}

	RGHandle FaluEngine::RenderGraph::createTexture(const char* name, const RGTextureDesc& desc)
	{
		const RGHandle h = importResource(name, false);
		if (h.isValid())
		{
			m_resources[h.index].transient = true;
			m_resources[h.index].desc = desc;
		}
		return h;
	}

	RGPhysicalTexture* FaluEngine::RenderGraph::texture(RGHandle h) const
	{
		return h.index < m_resources.size() ? m_resources[h.index].physical : nullptr;
	}

	uint32_t RenderGraph::bitOf(RGHandle h)
	{
		if (h.index >= m_resources.size())
		{
			m_invalidHandle = true;
			return 0;
		}
		return 1u << h.index;
	}

	void RenderGraph::markOutput(RGHandle h)
	{
		m_outputs |= bitOf(h);
	}

	RenderGraph::Builder RenderGraph::addPass(const char* name, std::function<void()> execute)
	{
		Pass pass;
		pass.name = name;
		pass.execute = std::move(execute);
		m_passes.push_back(std::move(pass));
		m_compiled = false;
		return Builder(*this, m_passes.size() - 1);
	}

	RenderGraph::Builder& RenderGraph::Builder::read(RGHandle h)
	{
		m_graph.m_passes[m_pass].reads |= m_graph.bitOf(h);
		return *this;
	}

	RenderGraph::Builder& RenderGraph::Builder::write(RGHandle h)
	{
		m_graph.m_passes[m_pass].writes |= m_graph.bitOf(h);
		return* this;
	}

	RenderGraph::Builder& RenderGraph::Builder::sideEffect()
	{
		m_graph.m_passes[m_pass].sideEffect = true;
		return *this;
	}

	bool RenderGraph::compile()
	{
		m_compiled = false;
		m_error.clear();
		if (m_invalidHandle)
		{
			m_error = "invalid resource handle or too many resources";
			return false;
		}

		uint32_t needed = m_outputs;
		for (std::size_t i = m_passes.size(); i-- > 0;)
		{
			Pass& p = m_passes[i];
			p.culled = !p.sideEffect && (p.writes & needed) == 0;
			if (!p.culled) needed |= p.reads;
		}

		uint32_t valid = 0;
		for (std::size_t r = 0; r < m_resources.size(); ++r)
		{
			m_resources[r].lifetime = {};
			if (m_resources[r].hasContents) valid |= 1u << r;
		}

		for (std::size_t i = 0; i < m_passes.size(); ++i)
		{
			const Pass& p = m_passes[i];
			if (p.culled) continue;

			for (std::size_t r = 0; r < m_resources.size(); ++r)
			{
				const uint32_t bit = 1u << r;
				if((p.reads& bit) && !(valid& bit))
				{
					m_error = std::string("pass '") + p.name + "' reads '"
						+ m_resources[r].name + "' before it is written";
					return false;
				}

				if ((p.reads | p.writes) & bit)
				{
					Lifetime& life = m_resources[r].lifetime;
					if (life.first < 0) life.first = static_cast<int>(i);
					life.last = static_cast<int>(i);
				}
			}
			valid |= p.writes;
		}
		m_compiled = true;
		return true;
	}

	void RenderGraph::execute(IRGAllocator& allocator)
	{
		if (!m_compiled) return;
		for (std::size_t i = 0;i < m_passes.size();++i)
		{
			const Pass& p = m_passes[i];
			if (p.culled) continue;
			const int index = static_cast<int>(i);

			for (Resource& r : m_resources)
			{
				if (r.transient && r.lifetime.first == index) r.physical = allocator.acquire(r.desc);
			}

			if (p.execute) p.execute();

			for (Resource& r : m_resources)
			{
				if (r.physical && r.lifetime.last == index)
				{
					allocator.release(r.physical);
					r.physical = nullptr;
				}
			}
		}
	}
} // namespace FaluEngine
