#include "PlatformUtil.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <ShlObj.h>
#include <ShObjIdl.h>
#include <shellapi.h>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"shell32.lib")
#endif

namespace Editor
{
#ifdef _WIN32
	
	std::optional<std::filesystem::path> pickFolder(const std::wstring& title, const std::filesystem::path& initial)
	{
		const HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		const bool needUninit = SUCCEEDED(initHr);

		std::optional<std::filesystem::path> result;
		IFileOpenDialog* dialog = nullptr;
		if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
			CLSCTX_ALL, IID_PPV_ARGS(&dialog))) && dialog)
		{
			DWORD options = 0;
			dialog->GetOptions(&options);
			dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
			dialog->SetTitle(title.c_str());

			std::error_code ec;
			if (!initial.empty() && std::filesystem::exists(initial, ec))
			{
				IShellItem* folder = nullptr;	
				if (SUCCEEDED(SHCreateItemFromParsingName(initial.wstring().c_str(), nullptr, IID_PPV_ARGS(&folder))) && folder)
				{
					dialog->SetFolder(folder);
					folder->Release();
				}
			}

			if (SUCCEEDED(dialog->Show(GetActiveWindow())))
			{
				IShellItem* item = nullptr;
				if (SUCCEEDED(dialog->GetResult((&item)) && item))
				{
					PWSTR path = nullptr;
					if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
					{
						result = std::filesystem::path(path);
						CoTaskMemFree(path);
					}
					item->Release();
				}
			}
			dialog->Release();
		}
		if (needUninit) CoUninitialize();
		
		return result;
	}
	bool openInExplorer(const std::filesystem::path& folder)
	{
		const auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"Open", folder.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL));
		
		return r > 32;
	}
	bool launchExecutable(const std::filesystem::path& exe)
	{
		const std::wstring exeW = exe.wstring();
		const std::wstring dirW = exe.parent_path().wstring();
		std::wstring cms = L"\"" + exeW + L"\"";

		STARTUPINFOW si = {};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessW(exeW.c_str(), cms.data(), nullptr, nullptr, FALSE, 0, nullptr, dirW.c_str(), &si, &pi))
			return false;
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return true;
	}
#else
	std::optional<std::filesystem::path> pickFolder(const std::wstring&, const std::filesystem::path&)
	{
		return std::nullopt;
	}
	bool openInExplorer(const std::filesystem::path&)
	{
		return false;
	}
	bool launchExecutable(const std::filesystem::path&)
	{
		return false;
	}
#endif
}

