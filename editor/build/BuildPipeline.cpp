#include "BuildPipeline.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <fstream>
#include <set>
#include <system_error>

namespace Editor
{
	namespace fs = std::filesystem;

	namespace
	{
		/// @brief 文字列を小文字に変換
		/// @param s 
		/// @return 
		std::string lower(std::string s)
		{
			std::transform(s.begin(), s.end(), s.begin(), 
				[](unsigned char c) {return static_cast<char>(std::tolower(c)); });
			return s;
		}

		/// @brief 先頭(最上位フォルダ)要素
		/// @param rel 
		/// @return 
		std::string firstComponent(const fs::path& rel)
		{
			for (auto& part : rel) return lower(part.generic_string());
			return {};
		}

		std::string u8(const fs::path& p)
		{
			const auto s = p.u8string();
			return std::string(s.begin(), s.end());
		}

		/// @brief コンポーネントの一致を名称から確認する
		/// @param a 
		/// @param b 
		/// @return 
		bool componentsEqual(const fs::path& a, const fs::path& b)
		{
			return lower(a.generic_string()) == lower(b.generic_string());
		}

		/// @brief 
		/// @param child 
		/// @param parent 
		/// @return 
		bool isSameOrInside(const fs::path& child, const fs::path& parent)
		{
			std::error_code ec;
			const fs::path c = fs::weakly_canonical(child, ec);
			if (ec)return false;
			const fs::path p = fs::weakly_canonical(parent, ec);
			if (ec)return false;
			auto ci = c.begin();
			for (auto pi = p.begin(); pi != p.end(); ++pi, ++ci)
			{
				if (ci == c.end() || !componentsEqual(*pi, *ci)) return false;
			}
			return true;
		}

		struct CopyItem
		{
			fs::path src;
			fs::path dst;
			uint64_t size = 0;
		};

		void collect(const fs::path& dir, const fs::path& dstDir,
			const std::function<bool(const fs::path&)>& exclude, std::vector<CopyItem>& out)
		{
			std::error_code ec;
			if (!fs::exists(dir, ec)) return;
			fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
			for (; !ec && it != end; it.increment(ec))
			{
				const fs::path rel = it->path().lexically_relative(dir);
				if (rel.empty()) continue;
				std::error_code ec2;
				if (it->is_directory(ec2))
				{
					if (exclude(rel)) it.disable_recursion_pending();
					continue;
				}
				if (!it->is_regular_file(ec2) || exclude(rel)) continue;
				CopyItem item;
				item.src = it->path();
				item.dst = dstDir / rel;
				item.size = static_cast<uint64_t>(it->file_size(ec2));
				if (ec2) item.size = 0;
				out.push_back(std::move(item));
			}
		}
	}


	BuildPipeline::~BuildPipeline()
	{
		cancel();
		join();
	}

	bool BuildPipeline::start(const BuildSettings& settings, const std::filesystem::path& root, LogFn log)
	{
		if (m_running.load()) return false;
		join();
		m_cancel.store(false);
		m_progress.store(0.0f);
		{
			std::lock_guard<std::mutex> lk(m_mutex);
			m_hasReport = false;
			m_status = "Starting...";
		}
		m_running.store(true);
		m_thread = std::make_unique<std::thread>([this, settings, root, log]() {
			BuildReport rep = run(settings, root, &m_progress, &m_cancel, log,
				[this](const std::string& s) {std::lock_guard<std::mutex> lk(m_mutex);
			m_status = s; });
			{
				std::lock_guard<std::mutex> lk(m_mutex);
				m_report = std::move(rep);
				m_hasReport = true;
			}
			m_running.store(false);
			});
		return true;
	}

	void BuildPipeline::cancel()
	{
		m_cancel.store(true);
	}

	std::string BuildPipeline::status() const
	{
		std::lock_guard<std::mutex> lk(m_mutex);
		return m_status;
	}

	bool BuildPipeline::takeReport(BuildReport& out)
	{
		if (m_running.load()) return false;
		std::lock_guard<std::mutex> lk(m_mutex);
		if (!m_hasReport) return false;
		out = std::move(m_report);
		m_hasReport = false;
		return true;
	}

	BuildReport BuildPipeline::run(const BuildSettings& settings, const std::filesystem::path& root, std::atomic<float>* progress, std::atomic<bool>* cancel, const LogFn& log, const std::function<void(const std::string&)>& setStatus)
	{
		using Clock = std::chrono::steady_clock;
		const auto t0 = Clock::now();
		BuildReport rep;

		auto say = [&](const std::string& m) {if (log) log(m); };
		auto status = [&](const std::string& m) { if (setStatus) setStatus(m); };
		auto setProgress = [&](float v) {if (progress) progress->store(std::clamp(v, 0.0f, 1.0f)); };
		auto isCancelled = [&]() {return cancel && cancel->load(); };
		auto fail = [&](std::string msg) {
			rep.success = false;
			rep.error = std::move(msg);
			rep.seconds = std::chrono::duration<double>(Clock::now() - t0).count();
			say("Build failed: " + rep.error);
			return rep;
			};

		setProgress(0.0f);
		status("Validating...");

		//=== 設定の確認 ====
		FaluEngine::GameConfig cfg = settings.game;
		cfg.sanitize();

		const fs::path exeSrc = root / kRuntimeExeName;
		const fs::path modulesSrc = root / "modules";
		const fs::path assetsSrc = root / "assets";
		std::error_code ec;
		if (!fs::exists(exeSrc, ec))
			return fail(std::string(kRuntimeExeName) + " not found in '" + u8(root) + "' (runtime was not built)");
		if (!fs::exists(modulesSrc / "FaluRuntime.dll", ec))
			return fail("modules/FaluRuntime.dll not found in '" + u8(root) + "'");
		if (!fs::exists(assetsSrc, ec))
			return fail("assets folder not found in '" + u8(root) + "'");


		// 起動シーンの確認
		if (cfg.startupScene.empty())
			return fail("Startup scene is not set.");
		if (!fs::exists(root / fromU8(cfg.startupScene), ec))
			return fail("Startup scene not found: " + cfg.startupScene);

		//=== ビルドに含めるシーンの確認
		std::set<std::string> sceneSet;
		std::vector<std::string> scenes;
		auto addScene = [&](const std::string& s) {
			if (sceneSet.insert(lower(s)).second) scenes.push_back(s);
			};
		addScene(cfg.startupScene);
		for (auto& s : cfg.scenes)
		{
			if (!fs::exists(root / fromU8(s), ec))
			{
				rep.warnings.push_back("Scene not found, skipped: " + s);
				continue;
			}
			addScene(s);
		}

		cfg.scenes = scenes;

		//==== 出力先の確認
		const fs::path out = settings.resolvedOutputDir(root);
		if (!out.is_absolute())
			return fail("Output folder mest be an absolute path: " + u8(out));
		if (isSameOrInside(out, assetsSrc) || isSameOrInside(out, modulesSrc))
			return fail("Output folder mest be inside the engine's assets/ or modules/ folder");
		if (isSameOrInside(root, out))
			return fail("Output folder must not contain the editor itself: " + u8(out));

		const bool outExists = fs::exists(out, ec);
		const bool outEmpty = !outExists || fs::is_empty(out, ec);
		const bool hasMarker = outExists && fs::exists(out / kMarkerFileName, ec);
		if (outExists && !outEmpty && settings.cleanOutput && !hasMarker)
			return fail("Output folder is not empty and was not created by a previous build. "
				"Choose an empty folder, or turn off 'Clean Output' to write into it: " + u8(out));

		if (!fs::exists(modulesSrc / "GameCode.dll", ec))
			rep.warnings.push_back("modules.GameCode.dll not found: C++ script will not beavailable in the build.");

		//=== コピー対象の収集(エディタで使用しているアセットを抽出してexe出力側にコピーする準備)
		status("Collecting files...");
		std::vector<CopyItem> items;
		{// exeデータを出力先のデータとして用意
			CopyItem exe;
			exe.src = exeSrc;
			exe.dst = out / fromU8(cfg.productName + ".exe");
			exe.size = static_cast<uint64_t>(fs::file_size(exeSrc, ec));
			items.push_back(std::move(exe));
		}
		// modulesに入っているデータを出力先データとしてitemsに格納
		collect(modulesSrc, out / "modules",
			[&](const fs::path& rel) {return excludeModule(rel, settings.includePdb); },items);
		// assetsに入っているデータを出力先データとしてitemsに格納
		collect(assetsSrc, out / "assets",
			[&](const fs::path& rel) {
				if (excludeAsset(rel)) return true;
				if (firstComponent(rel) == "scenes" && lower(rel.extension().generic_string()) == ".scene")
					return sceneSet.find(lower("assets/" + rel.generic_string())) == sceneSet.end();
				return false;
			}, items);

		uint64_t totalBytes = 0;
		for (auto& i : items) totalBytes += i.size;
		say("Build: " + std::to_string(items.size()) + " files, " + std::to_string(totalBytes / 1024) + " KB -> " + u8(out));

		if (isCancelled()) { rep.cancelled = true; rep.error = "Cancelled"; return rep; }

		//=== 出力先準備
		status("Preparing output folder...");
		if (outExists && settings.cleanOutput && !outEmpty)
		{
			for (auto& entry : fs::directory_iterator(out, ec))
			{
				std::error_code rc;
				fs::remove_all(entry.path(), rc);
				if (rc)
					return fail("Failed to clean output folder (is the game running?): " +
						u8(entry.path()) + " - " + rc.message());
			}
		}
		// 出力先のディレクトリを作成
		fs::create_directories(out, ec);
		if (ec)return fail("Failed to create output folder: " + u8(out) + " - " + ec.message());

		//==== 出力先にコピーデータをコピーする
		uint64_t doneBytes = 0;
		uint64_t copied = 0, skipped = 0;
		size_t index = 0;
		for (auto& item : items)
		{
			if (isCancelled())
			{
				rep.cancelled = true;
				rep.error = "Cancelled";
				rep.seconds = std::chrono::duration<double>(Clock::now() - t0).count();
				say("Build cancelled");
				return rep;
			}
			++index;
			if (index % 16 == 1 || index == items.size())
				status("Copying files (" + std::to_string(index) + "/" + std::to_string(items.size()) + ")");

			//==== 増分ビルドにより前回ビルド時のコピーファイルは対象外にする
			std::error_code se;
			const bool same = fs::exists(item.dst, se) && fs::file_size(item.dst, se) == item.size &&
				fs::last_write_time(item.dst, se) >= fs::last_write_time(item.src, se);
			if (same)
			{
				++skipped;
			}
			else
			{
				std::error_code ce;
				fs::create_directories(item.dst.parent_path(), ce);
				fs::copy_file(item.src, item.dst, fs::copy_options::overwrite_existing, ce);
				if (ce)
					return fail("Failed to copy '" + u8(item.src) + "' -> '" + u8(item.dst) + "': " + ce.message());
				++copied;
			}
			// コピーしたファイルのデータ量を記録
			doneBytes += item.size;
			setProgress(totalBytes > 0 ? 0.95f * static_cast<float>(static_cast<double>(doneBytes) / static_cast<double>(totalBytes))
				: 0.95f * static_cast<float>(index) / static_cast<float>(items.size()));
		}

		//==== 設定ファイルと目印
		status("Writing game.config.json...");
		if (!cfg.save(out / FaluEngine::GameConfig::kFileName))
			return fail("FAiled to write " + std::string(FaluEngine::GameConfig::kFileName));
		{
			std::ofstream marker(out / kMarkerFileName, std::ios::binary | std::ios::trunc);
			marker << "FaluEngine build\nproduct=" << cfg.productName << "\n";
		}

		rep.success = true;
		rep.fileCount = items.size();
		rep.byteCount = totalBytes;
		rep.outputDir = out;
		rep.exePath = out / fromU8(cfg.productName + ".exe");
		rep.seconds = std::chrono::duration<double>(Clock::now() - t0).count();
		setProgress(1.0f);
		status("Done");
		say("Build succeeded: " + std::to_string(copied) + " copied." + std::to_string(skipped) + 
			" unchanged," + std::to_string(rep.seconds) + " s");
		for (auto& w : rep.warnings) say("Warning: " + w);
		return rep;
	}

	bool BuildPipeline::excludeModule(const std::filesystem::path& relative, bool includePdb)
	{
		const std::string top = firstComponent(relative);
		if (top == "hot") return true;

		const std::string name = lower(relative.filename().generic_string());
		const std::string ext = lower(relative.extension().generic_string());
		if (name.rfind("faluedit", 0) == 0) return true;
		if (ext == ".pdb") return !includePdb;
		return ext == ".ilk" || ext == ".exp" || ext == ".lib" || ext == ".obj" || ext == ".idb";
	}

	bool BuildPipeline::excludeAsset(const std::filesystem::path& relative)
	{
		if (firstComponent(relative) == "templates") return true;

		const std::string name = lower(relative.filename().generic_string());
		const std::string ext = lower(relative.extension().generic_string());
		return ext == ".tmp" || name == ".gitkeep" || name == ".ds_store" || name == "thumbs.db";
	}


	/* Private */
	void BuildPipeline::join()
	{
		if (m_thread && m_thread->joinable()) m_thread->join();
		m_thread.reset();
	}
}
