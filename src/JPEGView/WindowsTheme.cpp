#include "stdafx.h"
#include "WindowsTheme.h"

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

namespace {

// Local OSVERSIONINFOW-compatible struct to call ntdll!RtlGetVersion without DDK headers
// (compiles cleanly under _WIN32_WINNT 0x0501).
struct LocalOsVersionInfoW {
	ULONG dwOSVersionInfoSize;
	ULONG dwMajorVersion;
	ULONG dwMinorVersion;
	ULONG dwBuildNumber;
	ULONG dwPlatformId;
	WCHAR szCSDVersion[128];
};

typedef LONG(WINAPI* RtlGetVersionFn)(LocalOsVersionInfoW*);
typedef int(WINAPI* SetPreferredAppModeFn)(int);
typedef void(WINAPI* FlushMenuThemesFn)();
typedef BOOL(WINAPI* AllowDarkModeForWindowFn)(HWND, BOOL);
typedef HRESULT(WINAPI* DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);

const DWORD kDwmwaUseImmersiveDarkModeOld = 19; // Windows 10 1809-1909
const DWORD kDwmwaUseImmersiveDarkMode = 20;    // Windows 10 2004+ / Windows 11
const DWORD kDwmwaSystemBackdropType = 38;      // Windows 11 22H2+ (build 22621+)
const DWORD kDwmwaMicaEffect = 1029;            // Windows 11 21H2 (build 22000)

// PreferredAppMode values for uxtheme.dll ordinal 135 (Win10 1903+).
const int kPreferredAppModeAllowDark = 1;
const int kPreferredAppModeForceDark = 2;
const int kPreferredAppModeForceLight = 3;

// DWM_SYSTEMBACKDROP_TYPE values for attribute 38 (Win11 22H2+).
const int kBackdropNone = 1;
const int kBackdropMica = 2;
const int kBackdropAcrylic = 3;
const int kBackdropMicaAlt = 4;

void GetRealWindowsVersion(ULONG& major, ULONG& build) {
	static ULONG s_major = 0;
	static ULONG s_build = 0;
	static bool s_initialized = false;
	if (!s_initialized) {
		s_initialized = true;
		HMODULE hNtdll = ::GetModuleHandleW(L"ntdll.dll");
		if (hNtdll != NULL) {
			RtlGetVersionFn pRtlGetVersion = reinterpret_cast<RtlGetVersionFn>(
				::GetProcAddress(hNtdll, "RtlGetVersion"));
			if (pRtlGetVersion != NULL) {
				LocalOsVersionInfoW info{};
				info.dwOSVersionInfoSize = sizeof(info);
				if (pRtlGetVersion(&info) == 0) {
					s_major = info.dwMajorVersion;
					s_build = info.dwBuildNumber;
				}
			}
		}
	}
	major = s_major;
	build = s_build;
}

HMODULE GetSystemDll(LPCWSTR dllName) {
	return ::LoadLibraryExW(dllName, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

HMODULE GetUxThemeModule() {
	static HMODULE s_hUxTheme = GetSystemDll(L"uxtheme.dll");
	return s_hUxTheme;
}

HMODULE GetDwmApiModule() {
	static HMODULE s_hDwmApi = GetSystemDll(L"dwmapi.dll");
	return s_hDwmApi;
}

bool IsBuildAtLeast(ULONG minMajor, ULONG minBuild) {
	ULONG major = 0, build = 0;
	GetRealWindowsVersion(major, build);
	return (major > minMajor) || (major == minMajor && build >= minBuild);
}

} // namespace

EWindowTheme WindowsTheme::ParseTheme(LPCTSTR sTheme) {
	if (sTheme != NULL) {
		if (_tcsicmp(sTheme, _T("dark")) == 0) {
			return WT_Dark;
		}
		if (_tcsicmp(sTheme, _T("light")) == 0) {
			return WT_Light;
		}
	}
	return WT_Auto;
}

EWindowBackdrop WindowsTheme::ParseBackdrop(LPCTSTR sBackdrop) {
	if (sBackdrop != NULL) {
		if (_tcsicmp(sBackdrop, _T("none")) == 0) {
			return WB_None;
		}
		if (_tcsicmp(sBackdrop, _T("micaalt")) == 0) {
			return WB_MicaAlt;
		}
		if (_tcsicmp(sBackdrop, _T("acrylic")) == 0) {
			return WB_Acrylic;
		}
	}
	return WB_Mica;
}

bool WindowsTheme::IsSystemDarkMode() {
	HKEY hKey = NULL;
	if (::RegOpenKeyExW(HKEY_CURRENT_USER,
		L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
		0, KEY_READ, &hKey) != ERROR_SUCCESS) {
		return false;
	}
	DWORD value = 1;
	DWORD type = 0;
	DWORD size = sizeof(value);
	LONG status = ::RegQueryValueExW(hKey, L"AppsUseLightTheme", NULL, &type,
		reinterpret_cast<LPBYTE>(&value), &size);
	::RegCloseKey(hKey);
	return (status == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(DWORD) && value == 0);
}

bool WindowsTheme::IsDarkModeActive(EWindowTheme theme) {
	if (theme == WT_Dark) {
		return true;
	}
	if (theme == WT_Light) {
		return false;
	}
	return IsSystemDarkMode();
}

void WindowsTheme::InitProcessTheme(EWindowTheme theme) {
	if (!IsBuildAtLeast(10, 18362)) {
		return;
	}
	HMODULE hUxTheme = GetUxThemeModule();
	if (hUxTheme == NULL) {
		return;
	}
	SetPreferredAppModeFn pSetPreferredAppMode = reinterpret_cast<SetPreferredAppModeFn>(
		::GetProcAddress(hUxTheme, MAKEINTRESOURCEA(135)));
	if (pSetPreferredAppMode != NULL) {
		int mode = kPreferredAppModeAllowDark;
		if (theme == WT_Dark) {
			mode = kPreferredAppModeForceDark;
		} else if (theme == WT_Light) {
			mode = kPreferredAppModeForceLight;
		}
		pSetPreferredAppMode(mode);
	}
	FlushMenuThemesFn pFlushMenuThemes = reinterpret_cast<FlushMenuThemesFn>(
		::GetProcAddress(hUxTheme, MAKEINTRESOURCEA(136)));
	if (pFlushMenuThemes != NULL) {
		pFlushMenuThemes();
	}
}

void WindowsTheme::ApplyToWindow(HWND hWnd, EWindowTheme theme, EWindowBackdrop backdrop) {
	if (hWnd == NULL) {
		return;
	}

	InitProcessTheme(theme);
	const bool bDark = IsDarkModeActive(theme);

	if (IsBuildAtLeast(10, 18362)) {
		HMODULE hUxTheme = GetUxThemeModule();
		if (hUxTheme != NULL) {
			AllowDarkModeForWindowFn pAllowDark = reinterpret_cast<AllowDarkModeForWindowFn>(
				::GetProcAddress(hUxTheme, MAKEINTRESOURCEA(133)));
			if (pAllowDark != NULL) {
				pAllowDark(hWnd, bDark ? TRUE : FALSE);
			}
		}
	}

	HMODULE hDwmApi = GetDwmApiModule();
	if (hDwmApi == NULL) {
		return;
	}
	DwmSetWindowAttributeFn pDwmSetAttr = reinterpret_cast<DwmSetWindowAttributeFn>(
		::GetProcAddress(hDwmApi, "DwmSetWindowAttribute"));
	if (pDwmSetAttr == NULL) {
		return;
	}

	if (IsBuildAtLeast(10, 17763)) {
		BOOL useDark = bDark ? TRUE : FALSE;
		HRESULT hr = pDwmSetAttr(hWnd, kDwmwaUseImmersiveDarkMode, &useDark, sizeof(useDark));
		if (FAILED(hr)) {
			pDwmSetAttr(hWnd, kDwmwaUseImmersiveDarkModeOld, &useDark, sizeof(useDark));
		}
	}

	// Apply backdrop to the non-client DWM frame only; never extend DWM glass over GDI BitBlt canvas.
	if (IsBuildAtLeast(10, 22621)) {
		int backdropValue = kBackdropMica;
		switch (backdrop) {
		case WB_None:
			backdropValue = kBackdropNone;
			break;
		case WB_MicaAlt:
			backdropValue = kBackdropMicaAlt;
			break;
		case WB_Acrylic:
			backdropValue = kBackdropAcrylic;
			break;
		case WB_Mica:
		default:
			backdropValue = kBackdropMica;
			break;
		}
		pDwmSetAttr(hWnd, kDwmwaSystemBackdropType, &backdropValue, sizeof(backdropValue));
	} else if (IsBuildAtLeast(10, 22000)) {
		BOOL enableMica = (backdrop == WB_Mica || backdrop == WB_MicaAlt) ? TRUE : FALSE;
		pDwmSetAttr(hWnd, kDwmwaMicaEffect, &enableMica, sizeof(enableMica));
	}
}
