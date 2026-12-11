#include "DirectoryWatcher.h"

namespace Editor
{
	bool DirectoryWatcher::start(const std::filesystem::path& dir)
	{
		stop();
		std::error_code ec;
		if (!std::filesystem::is_directory(dir, ec)) return false;

		m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		if (!m_stopEvent) return false;

		m_dirty = false;
		m_thread = std::thread([this, dir]() {threadMain(dir); });
		return true;
	}

	void DirectoryWatcher::stop()
	{
		if (m_thread.joinable())
		{
			SetEvent(m_stopEvent);
			m_thread.join();
		}
		if (m_stopEvent)
		{
			CloseHandle(m_stopEvent);
			m_stopEvent = nullptr;
		}
	}

	bool DirectoryWatcher::pollChangeed(uint64_t quietMs)
	{
		if (!m_dirty.load()) return false;
		if (GetTickCount64() - m_lastChangeTick.load() < quietMs)return false;
		m_dirty = false;
		return true;
	}

	void DirectoryWatcher::threadMain(std::filesystem::path dir)
	{
		HANDLE hDir = CreateFileW(dir.c_str(), FILE_LIST_DIRECTORY,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
			OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
		if (hDir == INVALID_HANDLE_VALUE) return;

		HANDLE ioEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		alignas(DWORD) char buffer[16 * 1024];
		 
		while(ioEvent)
		{ 
			OVERLAPPED ov = {};
			ov.hEvent = ioEvent;
			ResetEvent(ioEvent);

			if (!ReadDirectoryChangesW(hDir, buffer, sizeof(buffer), TRUE,
				FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
				FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE,
				nullptr, &ov, nullptr))
				break;
			
			const HANDLE waits[2] = { ioEvent,m_stopEvent };
			if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0)
			{
				CancelIoEx(hDir, &ov);
				DWORD ignored = 0;
				GetOverlappedResult(hDir, &ov, &ignored, TRUE);
				break;
			}

			DWORD bytes = 0;
			if (!GetOverlappedResult(hDir, &ov, &bytes, FALSE)) break;

			m_lastChangeTick = GetTickCount64();
			m_dirty = true;
		}

		if (ioEvent) CloseHandle(ioEvent);
		CloseHandle(hDir);
	}
}
