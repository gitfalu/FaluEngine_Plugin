#include "RiverSolver.h"

namespace FaluEngine
{
	namespace
	{
		glm::vec3 catmullRom(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
			const glm::vec3& p3, float t)
		{
			const float t2 = t * t, t3 = t2 * t;
			return 0.5f * ((2.0f * p1) + (-p0 + p2) * t
				+ (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2
				+ (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
		}
	}

	void RiverPath::build(const std::vector<glm::vec3>& control, uint32_t samplesPerSegment)
	{
		m_pts.clear();
		m_cum.clear();
		if (control.size() < 2) return;
		samplesPerSegment = (std::max)(samplesPerSegment, 2u);

		const int n = static_cast<int>(control.size());
		auto at = [&](int i) {return control[static_cast<size_t>(std::clamp(i, 0, n - 1))]; }; // 
		for (int i = 0; i + 1 < n; ++i)
			for (uint32_t k = 0; k < samplesPerSegment; ++k)
				m_pts.push_back(catmullRom(at(i - 1), at(i), at(i + 1), at(i + 2),
					static_cast<float>(k) / static_cast<float>(samplesPerSegment)));
		m_pts.push_back(control.back());

		m_cum.resize(m_pts.size());
		m_cum[0] = 0.0f;
		for (size_t i = 1; i < m_pts.size(); ++i)
			m_cum[i] = m_cum[i - 1] + glm::length(m_pts[i] - m_pts[i - 1]);
	}

	void RiverPath::sampleAt(float s, glm::vec3& pos, glm::vec3& tangent) const
	{
		if (!valid()) { pos = glm::vec3(0.0f); tangent = glm::vec3(0.0f, 0.0f, 1.0f); return; }
		s = std::clamp(s, 0.0f, length());
		size_t i = static_cast<size_t>(std::upper_bound(m_cum.begin(), m_cum.end(), s) - m_cum.begin());
		i = std::clamp<size_t>(i, 1, m_pts.size() - 1);

		const float seg = m_cum[i] - m_cum[i - 1];
		const float f = seg > 1e-8f ? (s - m_cum[i - 1]) / seg : 0.0f;
		pos = glm::mix(m_pts[i - 1], m_pts[i], f);

		glm::vec3 t0 = m_pts[i] - m_pts[i - 1];
		glm::vec3 t1 = (i + 1 < m_pts.size()) ? m_pts[i + 1] - m_pts[i] : t0;
		glm::vec3 t2 = (i >= 2) ? m_pts[i - 1] - m_pts[i - 2] : t0;
		glm::vec3 t = glm::mix(t2, t1, 0.5f) * (1.0f - std::abs(f - 0.5f)) + t0 * std::abs(f - 0.5f);
		const float tl = glm::length(t);
		tangent = tl > 1e-8f ? t / tl : glm::vec3(0.0f, 0.0f, 1.0f);
	}

	bool RiverPath::nearest(const glm::vec3& p, Nearest& out) const
	{
		if (!valid()) return false;
		float bestD2 = std::numeric_limits<float>::max();
		for (size_t i = 1; i < m_pts.size(); ++i)
		{
			const glm::vec2 a(m_pts[i - 1].x, m_pts[i - 1].z), b(m_pts[i].x, m_pts[i].z), q(p.x, p.z);
			const glm::vec2 ab = b - a;
			const float l2 = glm::dot(ab, ab);
			const float f = l2 > 1e-10f ? std::clamp(glm::dot(q - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
			const glm::vec2 cp = a + ab * f;
			const glm::vec2 d = q - cp;
			const float d2 = glm::dot(d, d);
			if (d2 < bestD2)
			{
				bestD2 = d2;
				out.s = m_cum[i - 1] + f * (m_cum[i] - m_cum[i - 1]);
			}
		}
		glm::vec3 c, t;
		sampleAt(out.s, c, t);
		out.center = c;
		out.tangent = t;
		out.distXZ = std::sqrt(bestD2);
		const glm::vec3 right = rightOf(t);
		out.lateral = glm::dot(glm::vec3(p.x - c.x, 0.0f, p.z - c.z), right);

		return true;
	}

	glm::vec3 evalRiverFlow(const RiverPath& path, const RiverParams& rp, const glm::vec3& p)
	{
		RiverPath::Nearest n;
		if (!path.nearest(p, n)) return glm::vec3(0.0f);
		const float half = 0.5f * rp.width;
		if (half <= 1e-6f || std::abs(n.lateral) > half) return glm::vec3(0.0f);
		const float k = n.lateral / half;
		const float prof = 1.0f - 0.7f * k * k;
		glm::vec3 t = n.tangent; t.y = 0.0f;
		const float tl = glm::length(t);
		if (tl < 1e-6f) return glm::vec3(0.0f);

		const float along = glm::dot(glm::vec3(p.x - n.center.x, 0.0f, p.z - n.center.z), t / tl);
		if ((n.s <= 1e-4f && along < 0.0f) || (n.s >= path.length() - 1e-4f && along > 0.0f))
			return glm::vec3(0.0f);
		return (t / tl) * (rp.flowSpeed * prof);
	}
}