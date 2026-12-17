#pragma once
#include <windows.h>
#include <tchar.h>
#include <shlwapi.h>
#include <wininet.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <objbase.h>
#include "dexpot.h"

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "bcrypt.lib")

typedef std::basic_string<TCHAR> tstring;

// Mensaje único enviado por VirtualDesktopAccessor.dll mediante RegisterPostMessageHook
// wParam = índice escritorio anterior (0-based), lParam = índice escritorio actual (0-based)
#define WM_VDA_HOOK_BASE        (WM_APP + 200)
#define WM_VDA_DESKTOP_CREATED  (WM_VDA_HOOK_BASE + 0)
#define WM_VDA_DESKTOP_DESTROYED (WM_VDA_HOOK_BASE + 1)
#define WM_VDA_DESKTOP_MOVED    (WM_VDA_HOOK_BASE + 3)
#define WM_VDA_DESKTOP_RENAMED  (WM_VDA_HOOK_BASE + 4)
// #define WM_VDA_DESKTOP_CHANGED  (WM_VDA_HOOK_BASE + 5)
#define WM_VDA_DESKTOP_CHANGED  (WM_APP + 200)

// Comprueba si el SO tiene el gestor de escritorios virtuales estándar (Windows 10/11)
inline bool HasStandardVirtualDesktops() {
	HKEY hKey = NULL;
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
	HWND    hHookListener;
	HANDLE  hRegEvent;
	HKEY    hVdKey;

	typedef int (*FnGetDesktopCount)();
	typedef int (*FnGetCurrentDesktopNumber)();
	typedef int (*FnGetWindowDesktopNumber)(HWND);
	typedef int (*FnMoveWindowToDesktopNumber)(HWND, int);
	typedef void (*FnGoToDesktopNumber)(int);
	typedef int (*FnGetDesktopName)(int, unsigned char*, size_t);
	typedef int (*FnIsPinnedWindow)(HWND);
	typedef int (*FnRegisterPostMessageHook)(HWND, UINT);
	typedef int (*FnUnregisterPostMessageHook)(HWND);

	FnGetDesktopCount pGetDesktopCount;
	FnGetCurrentDesktopNumber pGetCurrentDesktopNumber;
	FnGetWindowDesktopNumber pGetWindowDesktopNumber;
	FnMoveWindowToDesktopNumber pMoveWindowToDesktopNumber;
	FnGoToDesktopNumber pGoToDesktopNumber;
	FnGetDesktopName pGetDesktopName;
	FnIsPinnedWindow pIsPinnedWindow;
	FnRegisterPostMessageHook pRegisterPostMessageHook;
	FnUnregisterPostMessageHook pUnregisterPostMessageHook;

	tstring GetDllPath() {
		TCHAR path[MAX_PATH] = { 0 };
		GetModuleFileName(NULL, path, MAX_PATH);
		PathRemoveFileSpec(path);
		PathAppend(path, _T("VirtualDesktopAccessor.dll"));
		return tstring(path);
	}
    
	typedef GUID (*FnGetDesktopId)(int);
	FnGetDesktopId pGetDesktopId;

	tstring FormatGuid(const GUID& g) {
		WCHAR wBuf[64] = { 0 };
		if (StringFromGUID2(g, wBuf, 64) > 0) {
#ifdef UNICODE
			return tstring(wBuf);
#else
			char aBuf[64] = { 0 };
			WideCharToMultiByte(CP_ACP, 0, wBuf, -1, aBuf, 64, NULL, NULL);
			return tstring(aBuf);
#endif
		}
		return _T("");
	}

	bool IsWindows11OrGreater() {
		HKEY hKey = NULL;
		DWORD buildNum = 0;
		if (RegOpenKeyEx(HKEY_LOCAL_MACHINE,
			_T("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
			TCHAR buf[32] = { 0 };
			DWORD sz = sizeof(buf);
			if (RegQueryValueEx(hKey, _T("CurrentBuildNumber"), NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
				buildNum = (DWORD)_ttoi(buf);
			}
			RegCloseKey(hKey);
		}
		return (buildNum >= 22000);
	}

	// Verifica que el archivo descargado sea un binario PE válido (cabecera MZ) y calcula su SHA-256
	bool VerifyDownloadedDllIntegrity(const std::vector<BYTE>& data) {
		if (data.size() < 4096 || data[0] != 'M' || data[1] != 'Z') {
			return false;
		}

		BCRYPT_ALG_HANDLE hAlg = NULL;
		BCRYPT_HASH_HANDLE hHash = NULL;
		bool hashOk = false;

		if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0) {
			DWORD hashLen = 0, cbData = 0;
			BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen, sizeof(DWORD), &cbData, 0);
			std::vector<BYTE> hash(hashLen, 0);

			if (BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0) >= 0) {
				if (BCryptHashData(hHash, (PUCHAR)&data[0], (ULONG)data.size(), 0) >= 0 &&
					BCryptFinishHash(hHash, &hash[0], hashLen, 0) >= 0) {
					hashOk = true;
				}
				BCryptDestroyHash(hHash);
			}
			BCryptCloseAlgorithmProvider(hAlg, 0);
		}
		return hashOk;
	}

	// Descarga no bloqueante con timeout corto (4s) y escritura atómica (.tmp -> .dll)
	bool DownloadLatestDll(const tstring& destPath) {
		LPCTSTR url = IsWindows11OrGreater()
			? _T("https://github.com/Ciantic/VirtualDesktopAccessor/releases/latest/download/VirtualDesktopAccessor.dll")
			: _T("https://github.com/Ciantic/VirtualDesktopAccessor/releases/download/2019-windows10/VirtualDesktopAccessor.dll");

		HINTERNET hInet = InternetOpen(_T("ExplorerRouter/1.0"), INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
		if (!hInet) return false;

		DWORD timeoutMs = 4000;
		InternetSetOption(hInet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
		InternetSetOption(hInet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
		InternetSetOption(hInet, INTERNET_OPTION_SEND_TIMEOUT, &timeoutMs, sizeof(timeoutMs));

		HINTERNET hUrl = InternetOpenUrl(hInet, url, NULL, 0,
			INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_SECURE, 0);
		if (!hUrl) {
			InternetCloseHandle(hInet);
			return false;
		}

		DWORD statusCode = 0, statusSize = sizeof(statusCode);
		if (!HttpQueryInfo(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &statusSize, NULL) ||
			statusCode != 200) {
			InternetCloseHandle(hUrl);
			InternetCloseHandle(hInet);
			return false;
		}

		std::vector<BYTE> buffer;
		buffer.reserve(128 * 1024);
		BYTE chunk[8192];
		DWORD bytesRead = 0;

		while (InternetReadFile(hUrl, chunk, sizeof(chunk), &bytesRead) && bytesRead > 0) {
			buffer.insert(buffer.end(), chunk, chunk + bytesRead);
			if (buffer.size() > 2 * 1024 * 1024) { // Límite de seguridad 2MB
				buffer.clear();
				break;
			}
		}

		InternetCloseHandle(hUrl);
		InternetCloseHandle(hInet);

		if (!VerifyDownloadedDllIntegrity(buffer)) {
			return false;
		}

		tstring tmpPath = destPath + _T(".tmp");
		HANDLE hFile = CreateFile(tmpPath.c_str(), GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (hFile == INVALID_HANDLE_VALUE) return false;

		DWORD written = 0;
		BOOL writeOk = WriteFile(hFile, &buffer[0], (DWORD)buffer.size(), &written, NULL);
		CloseHandle(hFile);

		if (!writeOk || written != buffer.size()) {
			DeleteFile(tmpPath.c_str());
			return false;
		}

		if (!MoveFileEx(tmpPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			DeleteFile(tmpPath.c_str());
			return false;
		}
		return true;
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
		pRegisterPostMessageHook = (FnRegisterPostMessageHook)GetProcAddress(hDll, "RegisterPostMessageHook");
		pUnregisterPostMessageHook = (FnUnregisterPostMessageHook)GetProcAddress(hDll, "UnregisterPostMessageHook");
		pGetDesktopId = (FnGetDesktopId)GetProcAddress(hDll, "GetDesktopId");

		return (pGetDesktopCount && pGetCurrentDesktopNumber && pGetWindowDesktopNumber && pMoveWindowToDesktopNumber);
	}

	void InitRegistryWatcher() {
		CloseRegistryWatcher();
		if (RegOpenKeyEx(HKEY_CURRENT_USER,
			_T("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops"),
			0, KEY_NOTIFY, &hVdKey) == ERROR_SUCCESS) {
			hRegEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
			if (hRegEvent) {
				RegNotifyChangeKeyValue(hVdKey, TRUE,
					REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET,
					hRegEvent, TRUE);
			}
		}
	}

	void CloseRegistryWatcher() {
		if (hRegEvent) {
			CloseHandle(hRegEvent);
			hRegEvent = NULL;
		}
		if (hVdKey) {
			RegCloseKey(hVdKey);
			hVdKey = NULL;
		}
	}

public:
	WinNativeBackend() : hDll(NULL), hHookListener(NULL), hRegEvent(NULL), hVdKey(NULL),
		pGetDesktopCount(NULL), pGetCurrentDesktopNumber(NULL),
		pGetWindowDesktopNumber(NULL), pMoveWindowToDesktopNumber(NULL), pGoToDesktopNumber(NULL),
		pGetDesktopName(NULL), pIsPinnedWindow(NULL), pRegisterPostMessageHook(NULL),
		pUnregisterPostMessageHook(NULL), pGetDesktopId(NULL) {}

	~WinNativeBackend() {
		UnregisterDesktopHook();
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

	void RegisterDesktopHook(HWND hListenerWnd) {
		if (pRegisterPostMessageHook && hListenerWnd && IsWindow(hListenerWnd)) {
			hHookListener = hListenerWnd;
			pRegisterPostMessageHook(hListenerWnd, WM_VDA_DESKTOP_CHANGED);
		}
		InitRegistryWatcher();
	}

	void UnregisterDesktopHook() {
		CloseRegistryWatcher();
		if (pUnregisterPostMessageHook && hHookListener) {
			pUnregisterPostMessageHook(hHookListener);
			hHookListener = NULL;
		}
	}

	HANDLE GetRegistryChangeEvent() const {
		return hRegEvent;
	}

	void RearmRegistryWatcher() {
		if (hVdKey && hRegEvent) {
			RegNotifyChangeKeyValue(hVdKey, TRUE,
				REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET,
				hRegEvent, TRUE);
		}
	}
    
	tstring GetDesktopGuid(int index1Based) {
		if (index1Based <= 0) return _T("");
		int idx0 = index1Based - 1;

		// 1. Intento primario: leer bloque de 16 bytes desde VirtualDesktopIDs en el Registro (Win 10 y Win 11)
		HKEY hKey = NULL;
		if (RegOpenKeyEx(HKEY_CURRENT_USER,
			_T("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops"),
			0, KEY_READ, &hKey) == ERROR_SUCCESS) {
			DWORD type = 0, dataSize = 0;
			if (RegQueryValueEx(hKey, _T("VirtualDesktopIDs"), NULL, &type, NULL, &dataSize) == ERROR_SUCCESS &&
				type == REG_BINARY && dataSize >= (DWORD)((idx0 + 1) * sizeof(GUID))) {
				std::vector<BYTE> buf(dataSize);
				if (RegQueryValueEx(hKey, _T("VirtualDesktopIDs"), NULL, NULL, &buf[0], &dataSize) == ERROR_SUCCESS) {
					GUID g;
					memcpy(&g, &buf[idx0 * sizeof(GUID)], sizeof(GUID));
					RegCloseKey(hKey);
					return FormatGuid(g);
				}
			}
			RegCloseKey(hKey);
		}

		// 2. Fallback: VirtualDesktopAccessor.dll -> GetDesktopId(idx0)
		if (pGetDesktopId) {
			GUID g = pGetDesktopId(idx0);
			GUID emptyGuid = { 0 };
			if (memcmp(&g, &emptyGuid, sizeof(GUID)) != 0) {
				return FormatGuid(g);
			}
		}
		return _T("");
	}

	int GetDesktopCount() { return pGetDesktopCount ? pGetDesktopCount() : 1; }
	int GetCurrentDesktop() { return pGetCurrentDesktopNumber ? (pGetCurrentDesktopNumber() + 1) : 1; }

	// Devuelve 1..N si se determinó correctamente, o 0 si no se pudo determinar
	int GetWindowDesktop(HWND hWnd) {
		if (!pGetWindowDesktopNumber) return 0;
		int d = pGetWindowDesktopNumber(hWnd);
		return (d >= 0) ? (d + 1) : 0;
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
