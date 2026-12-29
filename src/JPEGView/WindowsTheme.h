#pragma once

// Window frame and context menu theme policy on Windows 10/11.
enum EWindowTheme {
	WT_Auto = 0,  // Follow Windows AppsUseLightTheme
	WT_Dark = 1,  // Force dark title bar and context menus
	WT_Light = 2  // Classic light Win32 title bar and menus
};

// Native non-client title bar backdrop material on Windows 11 (ignored on Windows 10).
enum EWindowBackdrop {
	WB_None = 0,
	WB_Mica = 1,
	WB_MicaAlt = 2,
	WB_Acrylic = 3
};

class WindowsTheme {
public:
	static EWindowTheme ParseTheme(LPCTSTR sTheme);
	static EWindowBackdrop ParseBackdrop(LPCTSTR sBackdrop);

	static bool IsSystemDarkMode();
	static bool IsDarkModeActive(EWindowTheme theme);

	// Configures process-level Win32 dark-mode menu support (no-op on pre-1903 Windows).
	static void InitProcessTheme(EWindowTheme theme);

	// Applies dark title bar, dark menu opt-in, and Windows 11 non-client backdrop to hWnd.
	static void ApplyToWindow(HWND hWnd, EWindowTheme theme, EWindowBackdrop backdrop);
};
