#include "stdafx.h"

#include "ICCProfileTransform.h"
#include "SettingsProvider.h"


#ifndef WINXP

#include <string>
#include <vector>
#include "Helpers.h"

// This define is necessary for 32-bit builds to work, for some reason
#define CMS_DLL
#include "lcms2.h"
#define TYPE_LabA_8 (COLORSPACE_SH(PT_Lab)|EXTRA_SH(1)|CHANNELS_SH(3)|BYTES_SH(1))

namespace {

// Serializes access to shared cmsHPROFILE objects and cmsCreateTransform (required by lcms2).
class CICCLock {
public:
	CICCLock() { ::InitializeCriticalSection(&m_cs); }
	~CICCLock() { ::DeleteCriticalSection(&m_cs); }
	CRITICAL_SECTION m_cs;
};

class CScopedICCLock {
public:
	explicit CScopedICCLock(CICCLock& lock) : m_cs(lock.m_cs) { ::EnterCriticalSection(&m_cs); }
	~CScopedICCLock() { ::LeaveCriticalSection(&m_cs); }
	CScopedICCLock(const CScopedICCLock&) = delete;
	CScopedICCLock& operator=(const CScopedICCLock&) = delete;
private:
	CRITICAL_SECTION& m_cs;
};

static CICCLock s_iccLock;
static void* s_sRGBProfile = NULL;
static void* s_monitorProfile = NULL;
static std::wstring s_monitorProfilePath;
static bool s_bMonitorInitialized = false;
static bool s_bHasCustomMonitorProfile = false;
static bool s_bForceSRGBOutput = false;

static const unsigned long long MAX_ICC_PROFILE_FILE_BYTES = 64ULL * 1024ULL * 1024ULL;

static std::wstring QueryMonitorProfilePath(HWND hWnd) {
	HMONITOR hMon = (hWnd != NULL)
		? ::MonitorFromWindow(hWnd, MONITOR_DEFAULTTOPRIMARY)
		: ::MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);

	HDC hDC = NULL;
	bool bDeleteDC = false;
	MONITORINFOEXW mi = {};
	mi.cbSize = sizeof(mi);
	if (hMon != NULL && ::GetMonitorInfoW(hMon, &mi)) {
		hDC = ::CreateDCW(L"DISPLAY", mi.szDevice, NULL, NULL);
		if (hDC != NULL) {
			bDeleteDC = true;
		}
	}
	if (hDC == NULL) {
		hDC = ::GetDC(NULL);
	}
	if (hDC == NULL) {
		return std::wstring();
	}

	std::wstring result;
	DWORD nLen = 0;
	::GetICMProfileW(hDC, &nLen, NULL);
	if (nLen > 1 && nLen <= 32768) {
		std::vector<wchar_t> buf(nLen, 0);
		if (::GetICMProfileW(hDC, &nLen, buf.data())) {
			result.assign(buf.data());
		}
	}

	if (bDeleteDC) {
		::DeleteDC(hDC);
	} else {
		::ReleaseDC(NULL, hDC);
	}
	return result;
}

// Caller must hold s_iccLock.
static void LoadMonitorProfileFromPathLocked(const std::wstring& icmPath) {
	if (s_bMonitorInitialized && _wcsicmp(s_monitorProfilePath.c_str(), icmPath.c_str()) == 0) {
		return;
	}
	if (s_monitorProfile != NULL) {
		cmsCloseProfile((cmsHPROFILE)s_monitorProfile);
		s_monitorProfile = NULL;
	}
	s_bHasCustomMonitorProfile = false;
	s_monitorProfilePath = icmPath;
	s_bMonitorInitialized = true;

	if (icmPath.empty()) {
		return;
	}

	// Treat the default Windows sRGB profile as standard sRGB so untagged images incur no transform overhead.
	size_t slashPos = icmPath.find_last_of(L"\\/");
	const wchar_t* baseName = (slashPos == std::wstring::npos) ? icmPath.c_str() : icmPath.c_str() + slashPos + 1;
	if (_wcsicmp(baseName, L"sRGB Color Space Profile.icm") == 0) {
		return;
	}

	HANDLE hFile = ::CreateFileW(icmPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return;
	}

	LARGE_INTEGER fileSize = {};
	std::vector<unsigned char> bytes;
	if (::GetFileSizeEx(hFile, &fileSize) && fileSize.QuadPart > 0 &&
		(unsigned long long)fileSize.QuadPart <= MAX_ICC_PROFILE_FILE_BYTES) {
		DWORD nToRead = (DWORD)fileSize.QuadPart;
		bytes.resize(nToRead);
		DWORD nRead = 0;
		if (!::ReadFile(hFile, bytes.data(), nToRead, &nRead, NULL) || nRead != nToRead) {
			bytes.clear();
		}
	}
	::CloseHandle(hFile);

	if (bytes.empty()) {
		return;
	}

	try {
		cmsHPROFILE hMon = cmsOpenProfileFromMem(bytes.data(), (cmsUInt32Number)bytes.size());
		if (hMon != NULL) {
			if (cmsGetColorSpace(hMon) == cmsSigRgbData) {
				s_monitorProfile = hMon;
				s_bHasCustomMonitorProfile = true;
			} else {
				cmsCloseProfile(hMon);
			}
		}
	} catch (...) {}
}

// Caller must hold s_iccLock.
static bool EnsureSRGBProfileLocked() {
	if (s_sRGBProfile == NULL) {
		try {
			s_sRGBProfile = cmsCreate_sRGBProfile();
		} catch (...) {}
	}
	return s_sRGBProfile != NULL;
}

} // namespace

void ICCProfileTransform::RefreshMonitorProfile(HWND hWnd)
{
	std::wstring icmPath = QueryMonitorProfilePath(hWnd);
	CScopedICCLock lock(s_iccLock);
	LoadMonitorProfileFromPathLocked(icmPath);
}

void ICCProfileTransform::ForceSRGBOutput(bool bForceSRGB)
{
	CScopedICCLock lock(s_iccLock);
	s_bForceSRGBOutput = bForceSRGB;
}

void* ICCProfileTransform::CreateTransform(const void* profile, unsigned int size, PixelFormat format)
{
	if (!CSettingsProvider::This().UseEmbeddedColorProfiles())
		return NULL;

	// Query monitor path outside lock if not yet initialized.
	std::wstring pendingMonitorPath;
	bool bNeedInitMonitor = false;
	{
		CScopedICCLock lock(s_iccLock);
		bNeedInitMonitor = !s_bForceSRGBOutput && !s_bMonitorInitialized;
	}
	if (bNeedInitMonitor) {
		pendingMonitorPath = QueryMonitorProfilePath(NULL);
	}

	CScopedICCLock lock(s_iccLock);
	if (!EnsureSRGBProfileLocked())
		return NULL; // lcms2.dll not found or out of memory
	if (!s_bForceSRGBOutput && !s_bMonitorInitialized) {
		LoadMonitorProfileFromPathLocked(pendingMonitorPath);
	}

	const bool bUseCustomMonitor = !s_bForceSRGBOutput && s_bHasCustomMonitorProfile && (s_monitorProfile != NULL);
	cmsHPROFILE hOutProfile = bUseCustomMonitor ? (cmsHPROFILE)s_monitorProfile : (cmsHPROFILE)s_sRGBProfile;
	cmsHPROFILE hInProfile = NULL;
	bool bCloseIn = false;

	if (profile != NULL && size > 0) {
		try {
			hInProfile = cmsOpenProfileFromMem(profile, size);
		} catch (...) {
			hInProfile = NULL;
		}
		if (hInProfile != NULL) {
			bCloseIn = true;
		} else if (bUseCustomMonitor) {
			// Fall back to sRGB -> monitor when embedded ICC bytes are corrupt.
			hInProfile = (cmsHPROFILE)s_sRGBProfile;
		} else {
			return NULL;
		}
	} else {
		// Untagged sRGB image: skip transform when output is already standard sRGB.
		if (!bUseCustomMonitor)
			return NULL;
		hInProfile = (cmsHPROFILE)s_sRGBProfile;
	}

	cmsColorSpaceSignature cs = cmsGetColorSpace(hInProfile);
	cmsUInt32Number inFormat = 0;
	cmsUInt32Number outFormat = 0;
	if (cs == cmsSigRgbData) {
		switch (format) {
			case FORMAT_BGRA:
				inFormat = TYPE_BGRA_8;
				outFormat = TYPE_BGRA_8;
				break;
			case FORMAT_RGBA:
				inFormat = TYPE_RGBA_8;
				outFormat = TYPE_BGRA_8;
				break;
			case FORMAT_RGBA_16:
				inFormat = TYPE_RGBA_16;
				outFormat = TYPE_BGRA_8;
				break;
			case FORMAT_BGR:
				inFormat = TYPE_BGR_8;
				outFormat = TYPE_BGR_8;
				break;
			case FORMAT_RGB:
				inFormat = TYPE_RGB_8;
				outFormat = TYPE_BGR_8;
				break;
			default:
				if (bCloseIn) cmsCloseProfile(hInProfile);
				return NULL;
		}
	} else if (cs == cmsSigGrayData) {
		switch (format) {
			case FORMAT_BGRA:
			case FORMAT_RGBA:
				inFormat = TYPE_GRAY_8;
				outFormat = TYPE_BGRA_8;
				break;
			case FORMAT_RGBA_16:
				inFormat = TYPE_GRAY_16;
				outFormat = TYPE_BGRA_8;
				break;
			case FORMAT_BGR:
			case FORMAT_RGB:
				inFormat = TYPE_GRAY_8;
				outFormat = TYPE_BGR_8;
				break;
			default:
				if (bCloseIn) cmsCloseProfile(hInProfile);
				return NULL;
		}
	} else {
		if (bCloseIn) cmsCloseProfile(hInProfile);
		return NULL;
	}

	cmsUInt32Number flags = cmsFLAGS_BLACKPOINTCOMPENSATION | cmsFLAGS_COPY_ALPHA;
	cmsHTRANSFORM transform = NULL;
	try {
		transform = cmsCreateTransform(hInProfile, inFormat, hOutProfile, outFormat, INTENT_RELATIVE_COLORIMETRIC, flags);
	} catch (...) {
		transform = NULL;
	}
	if (bCloseIn) cmsCloseProfile(hInProfile);
	return transform;
}

bool ICCProfileTransform::DoTransform(void* transform, const void* inputBuffer, void* outputBuffer, unsigned int width, unsigned int height, unsigned int stride)
{
	if (transform == NULL || inputBuffer == NULL || outputBuffer == NULL || width == 0 || height == 0)
		return false;

	// Use 64-bit size_t row arithmetic to avoid 32-bit stride*height wraparound up to 500M px (including 16-bit buffers).
	cmsUInt32Number inFormat = cmsGetTransformInputFormat(transform);
	cmsUInt32Number outFormat = cmsGetTransformOutputFormat(transform);
	const unsigned char* pIn = (const unsigned char*)inputBuffer;
	unsigned char* pOut = (unsigned char*)outputBuffer;

	if (inFormat == TYPE_GRAY_8 && outFormat == TYPE_BGR_8) {
		size_t inStride = (stride == 0) ? (size_t)Helpers::DoPadding(width * 3, 4) : (size_t)stride;
		size_t outStride = (size_t)Helpers::DoPadding(width * 3, 4);
		std::vector<unsigned char> grayRow(width);
		for (unsigned int y = 0; y < height; y++) {
			const unsigned char* srcRow = pIn + (size_t)y * inStride;
			unsigned char* dstRow = pOut + (size_t)y * outStride;
			for (unsigned int x = 0; x < width; x++) {
				grayRow[x] = srcRow[(size_t)x * 3];
			}
			cmsDoTransform(transform, grayRow.data(), dstRow, width);
		}
		return true;
	}
	if (inFormat == TYPE_GRAY_8 && outFormat == TYPE_BGRA_8) {
		size_t inStride = (stride == 0) ? (size_t)width * 4 : (size_t)stride;
		size_t outStride = (size_t)width * 4;
		std::vector<unsigned char> grayRow(width);
		std::vector<unsigned char> alphaRow(width);
		for (unsigned int y = 0; y < height; y++) {
			const unsigned char* srcRow = pIn + (size_t)y * inStride;
			unsigned char* dstRow = pOut + (size_t)y * outStride;
			// Snapshot gray + alpha before transforming so in-place buffers remain valid.
			for (unsigned int x = 0; x < width; x++) {
				size_t px = (size_t)x * 4;
				grayRow[x] = srcRow[px];
				alphaRow[x] = srcRow[px + 3];
			}
			cmsDoTransform(transform, grayRow.data(), dstRow, width);
			for (unsigned int x = 0; x < width; x++) {
				dstRow[(size_t)x * 4 + 3] = alphaRow[x];
			}
		}
		return true;
	}
	if (inFormat == TYPE_GRAY_16 && outFormat == TYPE_BGRA_8) {
		size_t inStride = (stride == 0) ? (size_t)width * 8 : (size_t)stride;
		size_t outStride = (size_t)width * 4;
		std::vector<unsigned short> grayRow16(width);
		std::vector<unsigned char> alphaRow(width);
		for (unsigned int y = 0; y < height; y++) {
			const unsigned short* srcRow16 = (const unsigned short*)(pIn + (size_t)y * inStride);
			unsigned char* dstRow = pOut + (size_t)y * outStride;
			for (unsigned int x = 0; x < width; x++) {
				size_t px = (size_t)x * 4;
				grayRow16[x] = srcRow16[px];
				alphaRow[x] = (unsigned char)(((unsigned int)srcRow16[px + 3] * 255u + 32768u) / 65535u);
			}
			cmsDoTransform(transform, grayRow16.data(), dstRow, width);
			for (unsigned int x = 0; x < width; x++) {
				dstRow[(size_t)x * 4 + 3] = alphaRow[x];
			}
		}
		return true;
	}

	size_t inBpp = 0;
	switch (inFormat) {
		case TYPE_RGBA_16:
			inBpp = 8;
			break;
		case TYPE_BGRA_8:
		case TYPE_RGBA_8:
		case TYPE_LabA_8:
			inBpp = 4;
			break;
		case TYPE_BGR_8:
		case TYPE_RGB_8:
		case TYPE_Lab_8:
			inBpp = 3;
			break;
		default:
			return false;
	}

	size_t outBpp = 0;
	switch (outFormat) {
		case TYPE_BGRA_8:
			outBpp = 4;
			break;
		case TYPE_BGR_8:
			outBpp = 3;
			break;
		default:
			return false;
	}

	size_t inStride = (stride == 0) ? (size_t)width * inBpp : (size_t)stride;
	size_t outStride = (size_t)Helpers::DoPadding(width * (int)outBpp, 4);
	for (unsigned int y = 0; y < height; y++) {
		cmsDoTransform(transform, pIn + (size_t)y * inStride, pOut + (size_t)y * outStride, width);
	}
	return true;
}

void ICCProfileTransform::DeleteTransform(void* transform)
{
	if (transform != NULL)
		cmsDeleteTransform(transform);
}

void* ICCProfileTransform::CreateLabTransform(PixelFormat format)
{
	bool bUseMonitor = CSettingsProvider::This().UseEmbeddedColorProfiles();
	std::wstring pendingMonitorPath;
	if (bUseMonitor) {
		bool bNeedInitMonitor = false;
		{
			CScopedICCLock lock(s_iccLock);
			bNeedInitMonitor = !s_bForceSRGBOutput && !s_bMonitorInitialized;
		}
		if (bNeedInitMonitor) {
			pendingMonitorPath = QueryMonitorProfilePath(NULL);
		}
	}

	CScopedICCLock lock(s_iccLock);
	cmsHPROFILE hLabProfile = NULL;
	try {
		hLabProfile = cmsCreateLab4Profile(cmsD50_xyY());
	} catch (...) {}

	if (hLabProfile == NULL || !EnsureSRGBProfileLocked()) {
		if (hLabProfile != NULL) cmsCloseProfile(hLabProfile);
		return NULL; // Could not create profile
	}

	cmsHPROFILE hOutProfile = (cmsHPROFILE)s_sRGBProfile;
	if (bUseMonitor && !s_bForceSRGBOutput) {
		if (!s_bMonitorInitialized) {
			LoadMonitorProfileFromPathLocked(pendingMonitorPath);
		}
		if (s_monitorProfile != NULL) {
			hOutProfile = (cmsHPROFILE)s_monitorProfile;
		}
	}

	// Create transform from CIELAB D50 (Photoshop "Lab mode") to monitor/sRGB.
	// Always active for Lab PSDs even when UseEmbeddedColorProfiles=false.
	cmsUInt32Number flags = cmsFLAGS_BLACKPOINTCOMPENSATION | cmsFLAGS_COPY_ALPHA;
	cmsUInt32Number inFormat, outFormat;
	switch (format) {
		case FORMAT_Lab:
			inFormat = TYPE_Lab_8;
			outFormat = TYPE_BGR_8;
			break;
		case FORMAT_LabA:
			inFormat = TYPE_LabA_8;
			outFormat = TYPE_BGRA_8;
			break;
		default:
			cmsCloseProfile(hLabProfile);
			return NULL;
	}
	cmsHTRANSFORM transform = NULL;
	try {
		transform = cmsCreateTransform(hLabProfile, inFormat, hOutProfile, outFormat, INTENT_RELATIVE_COLORIMETRIC, flags);
	} catch (...) {
		transform = NULL;
	}
	cmsCloseProfile(hLabProfile);
	return transform;
}

#else

// stub out lcms2 methods in an elegant way in XP build, as per suggestion https://github.com/sylikc/jpegview/commit/4b62f07e2a147a04a5014a5711d159670162e799#commitcomment-102738193

void* ICCProfileTransform::CreateTransform(const void* /* profile */, unsigned int /* size */, PixelFormat /* format */) {
	return NULL;
}

void ICCProfileTransform::RefreshMonitorProfile(HWND /* hWnd */) { }

void ICCProfileTransform::ForceSRGBOutput(bool /* bForceSRGB */) { }

bool ICCProfileTransform::DoTransform(void* /* transform */, const void* /* inputBuffer */, void* /* outputBuffer */, unsigned int /* width */, unsigned int /* height */, unsigned int /* stride */) {
	return false;
}

void ICCProfileTransform::DeleteTransform(void* /* transform */) { }

void* ICCProfileTransform::CreateLabTransform(PixelFormat /* format */) {
	return NULL;
}

#endif
