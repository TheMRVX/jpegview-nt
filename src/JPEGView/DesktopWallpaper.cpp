#include "StdAfx.h"
#include "DesktopWallpaper.h"
#include "JPEGImage.h"
#include "SaveImage.h"
#include "SettingsProvider.h"

namespace SetDesktopWallpaper {

	void SetFileAsWallpaper(CJPEGImage& /*image*/, LPCTSTR fileName)
	{
		if (fileName == NULL || fileName[0] == 0) {
			return;
		}
		CString sFullPath = Helpers::GetFullPathNameLong(fileName);
		if (sFullPath.IsEmpty()) {
			sFullPath = fileName;
		}
		// Preserve the user's existing Windows WallpaperStyle and TileWallpaper registry values
		::SystemParametersInfo(SPI_SETDESKWALLPAPER,
			0,
			(void*)(LPCTSTR)sFullPath,
			SPIF_UPDATEINIFILE | SPIF_SENDWININICHANGE);
	}

	void SetProcessedImageAsWallpaper(CJPEGImage& image)
	{
		LPCTSTR path = CSettingsProvider::This().WallpaperPath();
		if (path == NULL || path[0] == 0) {
			return;
		}

		CString sDir(path);
		while (!sDir.IsEmpty() && (sDir[sDir.GetLength() - 1] == _T('\\') || sDir[sDir.GetLength() - 1] == _T('/'))) {
			sDir = sDir.Left(sDir.GetLength() - 1);
		}
		if (sDir.IsEmpty()) {
			return;
		}

		CString fileName = sDir + _T("\\JPEGViewWallpaper.bmp");

		if (!CSaveImage::SaveImage(fileName, &image, false)) {
			return;
		}

		// Preserve the user's existing Windows WallpaperStyle and TileWallpaper registry values
		::SystemParametersInfo(SPI_SETDESKWALLPAPER,
			0,
			(void*)(LPCTSTR)fileName,
			SPIF_UPDATEINIFILE | SPIF_SENDWININICHANGE);
	}
}