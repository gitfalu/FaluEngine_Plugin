#include "FaluEngine/Prop.h"

namespace FaluEngine
{
	static thread_local PropCollector* tl_current = nullptr;

	PropCollector::PropCollector()
	{
		m_prev = tl_current;
		tl_current = this;
	}

	PropCollector::~PropCollector()
	{
		tl_current = m_prev;
	}

	std::vector<FieldDesc> PropCollector::finish(const void* base)
	{
		std::vector<FieldDesc> out;
		out.reserve(m_items.size());
		for (auto& it : m_items)
		{
			bool inside = false;
			for (auto& agg : m_items)
			{
				if (&agg == &it || agg.extent == 0) continue;
				const char* a = static_cast<const char*>(agg.address);
				const char* p = static_cast<const char*>(it.address);
				if (p >= a && p < a + agg.extent) { inside = true; break; }
			}
			if (inside) continue;

			it.desc.offset = static_cast<const char*>(it.address) - static_cast<const char*>(base);
			out.push_back(std::move(it.desc));
		}
		m_items.clear();
		return out;
	}

	void PropCollector::notify(const char* name, FieldType type, const FieldAttr& attr, const void* address)
	{
		if (!tl_current) return;
		FieldDesc d;
		d.name = name;
		d.type = type;
		d.attr = attr;
		tl_current->m_items.push_back({ std::move(d),address,0 });
	}

	void PropCollector::notifyAggregate(FieldDesc&& desc, const void* address, std::size_t extent)
	{
		if (!tl_current) return;
		tl_current->m_items.push_back({ std::move(desc),address,extent });
	}
}
