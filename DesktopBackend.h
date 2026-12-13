#pragma once
#include <windows.h>
#include <tchar.h>
#include <shlwapi.h>
#include <urlmon.h>
#include <wininet.h>
#include <string>
#include <vector>
#include "dexpot.h"

#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "wininet.lib")

typedef std::basic_string<TCHAR> tstring;

// Comprueba si el SO tiene el gestor de escritorios virtuales estándar (Windows 10/11)
inline bool HasStandardVirtualDesktops() {
	HKEY hKey = NULL;
	// CLSID de IVirtualDesktopManager (presente en Windows 10 y Windows 11, ausente en Windows 7/8)
	LONG res = RegOpenKeyEx(HKEY_CLASSES_ROOT,
		_T("CLSID\\{AA509086-5CA9-4C25-8F95-589D3C07B48A}"), 0, KEY_READ, &hKey);
	if (res == ERROR_SUCCESS) {
		RegCloseKey(hKey);
		return true;
	}
	return false;
}

class WinNativeBackend {
private:
	HMODULE hDll;
	typedef int (*FnGetDesktopCount)();
	typedef int (*FnGetCurrentDesktopNumber)();
	typedef int (*FnGetWindowDesktopNumber)(HWND);
	typedef int (*FnMoveWindowToDesktopNumber)(HWND, int);
	typedef void (*FnGoToDesktopNumber)(int);
	typedef int (*FnGetDesktopName)(int, unsigned char*, size_t);
	typedef int (*FnIsPinnedWindow)(HWND);

	FnGetDesktopCount pGetDesktopCount;
	FnGetCurrentDesktopNumber pGetCurrentDesktopNumber;
	FnGetWindowDesktopNumber pGetWindowDesktopNumber;
	FnMoveWindowToDesktopNumber pMoveWindowToDesktopNumber;
	FnGoToDesktopNumber pGoToDesktopNumber;
	FnGetDesktopName pGetDesktopName;
	FnIsPinnedWindow pIsPinnedWindow;

	tstring GetDllPath() {
		TCHAR path[MAX_PATH] = { 0 };
		GetModuleFileName(NULL, path, MAX_PATH);
		PathRemoveFileSpec(path);
		PathAppend(path, _T("VirtualDesktopAccessor.dll"));
		return tstring(path);
	}

	bool DownloadLatestDll(const tstring& destPath) {
		// Consulta la última release oficial en GitHub API para obtener la URL de descarga directa
		HINTERNET hNet = InternetOpen(_T("ExplorerRouter/1.0"), INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
		if (!hNet) return false;

		LPCTSTR hdr = _T("Accept: application/vnd.github.v3+json\r\n");
		HINTERNET hUrl = InternetOpenUrl(hNet,
			_T("https://github.com/Ciantic/VirtualDesktopAccessor/releases/latest/download"),
			hdr, (DWORD)_tcslen(hdr),
			INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);

		std::string json;
		if (hUrl) {
			char buf[4096];
			DWORD read = 0;
			while (InternetReadFile(hUrl, buf, sizeof(buf) - 1, &read) && read > 0) {
				buf[read] = '\0';
				json += buf;
			}
			InternetCloseHandle(hUrl);
		}
		InternetCloseHandle(hNet);

		// Busca "browser_download_url" que termine en VirtualDesktopAccessor.dll
		std::string downloadUrl;
		size_t pos = json.find("VirtualDesktopAccessor.dll\"");
		if (pos != std::string::npos) {
			size_t start = json.rfind("\"https://", pos);
			if (start != std::string::npos) {
				downloadUrl = json.substr(start + 1, (pos + 26) - (start + 1));
			}
		}
		if (downloadUrl.empty()) {
			downloadUrl = "https://github.com/Ciantic/VirtualDesktopAccessor/releases/latest/download/VirtualDesktopAccessor.dll";
		}

#ifdef UNICODE
		std::wstring wUrl(downloadUrl.begin(), downloadUrl.end());
		return SUCCEEDED(URLDownloadToFileW(NULL, wUrl.c_str(), destPath.c_str(), 0, NULL));
#else
		return SUCCEEDED(URLDownloadToFileA(NULL, downloadUrl.c_str(), destPath.c_str(), 0, NULL));
#endif
	}

	bool BindFunctions() {
		if (!hDll) return false;
		pGetDesktopCount = (FnGetDesktopCount)GetProcAddress(hDll, "GetDesktopCount");
		pGetCurrentDesktopNumber = (FnGetCurrentDesktopNumber)GetProcAddress(hDll, "GetCurrentDesktopNumber");
		pGetWindowDesktopNumber = (FnGetWindowDesktopNumber)GetProcAddress(hDll, "GetWindowDesktopNumber");
		pMoveWindowToDesktopNumber = (FnMoveWindowToDesktopNumber)GetProcAddress(hDll, "MoveWindowToDesktopNumber");
		pGoToDesktopNumber = (FnGoToDesktopNumber)GetProcAddress(hDll, "GoToDesktopNumber");
		pGetDesktopName = (FnGetDesktopName)GetProcAddress(hDll, "GetDesktopName");
		pIsPinnedWindow = (FnIsPinnedWindow)GetProcAddress(hDll, "IsPinnedWindow");
		return (pGetDesktopCount && pGetCurrentDesktopNumber && pGetWindowDesktopNumber && pMoveWindowToDesktopNumber);
	}

public:
	WinNativeBackend() : hDll(NULL), pGetDesktopCount(NULL), pGetCurrentDesktopNumber(NULL),
		pGetWindowDesktopNumber(NULL), pMoveWindowToDesktopNumber(NULL), pGoToDesktopNumber(NULL),
		pGetDesktopName(NULL), pIsPinnedWindow(NULL) {}

	~WinNativeBackend() {
		if (hDll) FreeLibrary(hDll);
	}

	// Carga la DLL y verifica que responda; si falla, descarga la última versión y reintenta
	bool InitializeAndVerify() {
		tstring dllPath = GetDllPath();
		if (PathFileExists(dllPath.c_str())) {
			hDll = LoadLibrary(dllPath.c_str());
			if (BindFunctions() && pGetDesktopCount() > 0) {
				return true; // Funciona correctamente
			}
			// Existe pero no responde a las órdenes (ej. actualización mayor de Windows) -> liberar para actualizar
			if (hDll) { FreeLibrary(hDll); hDll = NULL; }
		}

		// No existe o falló al responder -> intentar descargar desde GitHub
		if (DownloadLatestDll(dllPath)) {
			hDll = LoadLibrary(dllPath.c_str());
			if (BindFunctions() && pGetDesktopCount() > 0) {
				return true;
			}
		}
		return false;
	}

	int GetDesktopCount() { return pGetDesktopCount ? pGetDesktopCount() : 1; }
	int GetCurrentDesktop() { return pGetCurrentDesktopNumber ? (pGetCurrentDesktopNumber() + 1) : 1; }

	int GetWindowDesktop(HWND hWnd) {
		if (!pGetWindowDesktopNumber) return 1;
		int d = pGetWindowDesktopNumber(hWnd);
		return (d >= 0) ? (d + 1) : GetCurrentDesktop();
	}

	void MoveWindow(HWND hWnd, int dest1Based) {
		if (pMoveWindowToDesktopNumber && dest1Based > 0) {
			pMoveWindowToDesktopNumber(hWnd, dest1Based - 1);
		}
	}

	void SwitchDesktop(int dest1Based) {
		if (pGoToDesktopNumber && dest1Based > 0) {
			pGoToDesktopNumber(dest1Based - 1);
		}
	}

	bool IsWindowSticky(HWND hWnd) {
		return (pIsPinnedWindow && pIsPinnedWindow(hWnd) == 1);
	}

	tstring GetDesktopTitle(int index1Based) {
		if (!pGetDesktopName || index1Based <= 0) return _T("");
		unsigned char utf8Buf[256] = { 0 };
		if (pGetDesktopName(index1Based - 1, utf8Buf, sizeof(utf8Buf) - 1) > 0 && utf8Buf[0] != 0) {
#ifdef UNICODE
			wchar_t wBuf[256] = { 0 };
			MultiByteToWideChar(CP_UTF8, 0, (LPCCH)utf8Buf, -1, wBuf, 255);
			return tstring(wBuf);
#else
			return tstring((char*)utf8Buf);
#endif
		}
		return _T("");
	}
};