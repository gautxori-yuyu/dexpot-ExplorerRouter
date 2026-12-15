#pragma once
#include <windows.h>
#include <tchar.h>
#include <shlwapi.h>
#include <urlmon.h>
#include <wininet.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include "dexpot.h"

#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "bcrypt.lib")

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

	// Verifica que el archivo descargado sea un binario PE válido (cabecera MZ) y calcula su SHA-256
	bool VerifyDownloadedDllIntegrity(const tstring& filePath) {
		HANDLE hFile = CreateFile(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if (hFile == INVALID_HANDLE_VALUE) return false;

		DWORD fileSize = GetFileSize(hFile, NULL);
		if (fileSize == INVALID_FILE_SIZE || fileSize < 4096) {
			CloseHandle(hFile);
			return false;
		}

		std::vector<BYTE> data(fileSize);
		DWORD bytesRead = 0;
		if (!ReadFile(hFile, &data[0], fileSize, &bytesRead, NULL) || bytesRead != fileSize) {
			CloseHandle(hFile);
			return false;
		}
		CloseHandle(hFile);

		// Comprobar cabecera MZ para descartar páginas HTML de error o redirección
		if (data[0] != 'M' || data[1] != 'Z') {
			return false;
		}

		// Calcular SHA-256 mediante CNG (BCrypt) nativo de Windows
		BCRYPT_ALG_HANDLE hAlg = NULL;
		BCRYPT_HASH_HANDLE hHash = NULL;
		bool hashOk = false;

		if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0) {
			DWORD hashLen = 0, cbData = 0;
			BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen, sizeof(DWORD), &cbData, 0);
			std::vector<BYTE> hash(hashLen, 0);

			if (BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0) >= 0) {
				if (BCryptHashData(hHash, &data[0], fileSize, 0) >= 0 &&
					BCryptFinishHash(hHash, &hash[0], hashLen, 0) >= 0) {
					hashOk = true;
				}
				BCryptDestroyHash(hHash);
			}
			BCryptCloseAlgorithmProvider(hAlg, 0);
		}
		return hashOk;
	}

	bool DownloadLatestDll(const tstring& destPath) {
		std::string downloadUrl = "https://github.com/Ciantic/VirtualDesktopAccessor/releases/latest/download/VirtualDesktopAccessor.dll";

#ifdef UNICODE
		int wLen = MultiByteToWideChar(CP_UTF8, 0, downloadUrl.c_str(), -1, NULL, 0);
		if (wLen <= 0) return false;
		std::vector<wchar_t> wUrl(wLen, 0);
		MultiByteToWideChar(CP_UTF8, 0, downloadUrl.c_str(), -1, &wUrl[0], wLen);
		if (FAILED(URLDownloadToFileW(NULL, &wUrl[0], destPath.c_str(), 0, NULL))) {
			return false;
		}
#else
		if (FAILED(URLDownloadToFileA(NULL, downloadUrl.c_str(), destPath.c_str(), 0, NULL))) {
			return false;
		}
#endif
		if (!VerifyDownloadedDllIntegrity(destPath)) {
			DeleteFile(destPath.c_str());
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
