#include "GPUProfiler.h"
#include "core/Profiler.h"
#include "core/Logger.h"

namespace FaluEngine
{
	bool GPUProfiler::init(ID3D11Device* device)
	{
		D3D11_QUERY_DESC qd = {};
		for (auto& f : m_frames)
		{
			qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
			if (FAILED(device->CreateQuery(&qd, &f.disjoint))) return false;
			qd.Query = D3D11_QUERY_TIMESTAMP;
			for (auto& s : f.scopes)
			{
				if (FAILED(device->CreateQuery(&qd, &s.begin))) return false;
				if (FAILED(device->CreateQuery(&qd, &s.end))) return false;
			}
		}
		m_ready = true;
		LOG_INFO("GPUProfiler initialized");
		return true;
	}

	void GPUProfiler::shutdown()
	{
		for (auto& f : m_frames) f = Frame{};
		m_ready = false;
	}

	void GPUProfiler::beginFrame(ID3D11DeviceContext* ctx)
	{
		m_recording = false;
		if (!m_ready || !m_enabled) return;

		resolve(ctx);

		Frame& f = m_frames[m_write];
		if (f.pending) return;

		f.count = 0;
		ctx->Begin(f.disjoint.Get());
		m_recording = true;
		beginScope(ctx, "GPU Frame");
	}

	void GPUProfiler::endFrame(ID3D11DeviceContext* ctx)
	{
		if (!m_recording) return;
		endScope(ctx, 0);
		Frame& f = m_frames[m_write];
		ctx->End(f.disjoint.Get());
		f.pending = true;
		m_write = (m_write + 1) % kFrames;
		m_recording = false;
	}

	int GPUProfiler::beginScope(ID3D11DeviceContext* ctx, const char* name)
	{
		if (!m_recording) return -1;
		Frame& f = m_frames[m_write];
		if (f.count >= kMaxScopes) return -1;
		const int idx = static_cast<int>(f.count++);
		f.scopes[idx].name = name;
		ctx->End(f.scopes[idx].begin.Get());
		return idx;
	}

	void GPUProfiler::endScope(ID3D11DeviceContext* ctx, int index)
	{
		if (!m_recording || index < 0) return;
		ctx->End(m_frames[m_write].scopes[index].end.Get());
	}

	void GPUProfiler::resolve(ID3D11DeviceContext* ctx)
	{
		for (uint32_t i = 0; i < kFrames; ++i)
		{
			Frame& f = m_frames[(m_write + i) % kFrames];
			if (!f.pending) continue;

			D3D10_QUERY_DATA_TIMESTAMP_DISJOINT dj = {};
			if (ctx->GetData(f.disjoint.Get(), &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
				return;
			f.pending = false;
			if (dj.Disjoint) continue;

			const double toMs = 1000.0f / static_cast<double>(dj.Frequency);
			std::vector<GPUScopeResult> out;
			float total = 0.0f;
			bool ok = true;
			for (uint32_t s = 0; s < f.count && ok; ++s)
			{
				UINT64 b = 0, e = 0;
				if (ctx->GetData(f.scopes[s].begin.Get(), &b, sizeof(b), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
					ctx->GetData(f.scopes[s].end.Get(), &e, sizeof(e), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
				{
					ok = false;
					break;
				}
				const float ms = static_cast<float>(static_cast<double>(e - b) * toMs);
				if (s == 0) total = ms;
				else out.push_back({ f.scopes[s].name,ms });
			}
			if (ok) Profiler::get().setGpuFrame(out, total);
		}
	}


}
