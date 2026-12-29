
#include "StdAfx.h"
#include "ImageLoadThread.h"
#include <gdiplus.h>
#include <memory>
#include <thread>
#include <vector>
#include "JPEGImage.h"
#include "MessageDef.h"
#include "Helpers.h"
#include "SettingsProvider.h"
#include "ReaderBMP.h"
#include "ReaderTGA.h"
#include "BasicProcessing.h"
#ifdef WINXP
#include "dcraw_mod.h"
#endif
#include "TJPEGWrapper.h"
#include "PNGWrapper.h"
#ifndef WINXP
#include "JXLWrapper.h"
#include "HEIFWrapper.h"
#include "AVIFWrapper.h"
#include "RAWWrapper.h"
#include "SVGWrapper.h"
#endif
#include "WEBPWrapper.h"
#include "QOIWrapper.h"
#include "PSDWrapper.h"
#include "DDSWrapper.h"
#include "MaxImageDef.h"


using namespace Gdiplus;

// static initializers
volatile int CImageLoadThread::m_curHandle = 0;

/////////////////////////////////////////////////////////////////////////////////////////////
// static helpers
/////////////////////////////////////////////////////////////////////////////////////////////

// find image format of this image by reading some header bytes
static EImageFormat GetImageFormat(LPCTSTR sFileName) {
	FILE *fptr;
	if ((fptr = _tfopen(sFileName, _T("rb"))) == NULL) {
		return IF_Unknown;
	}
	unsigned char header[16];
	int nSize = (int)fread((void*)header, 1, 16, fptr);
	fclose(fptr);
	if (nSize < 2) {
		return IF_Unknown;
	}

	if (header[0] == 0x42 && header[1] == 0x4d) {
		return IF_WindowsBMP;
	} else if (header[0] == 0xff && header[1] == 0xd8) {
		return IF_JPEG;
	} else if (header[0] == 0x89 && header[1] == 'P' && header[2] == 'N' && header[3] == 'G' &&
		header[4] == 0x0d && header[5] == 0x0a && header[6] == 0x1a && header[7] == 0x0a) {
		return IF_PNG;
	} else if (header[0] == 'G' && header[1] == 'I' && header[2] == 'F' && header[3] == '8' &&
		(header[4] == '7' || header[4] == '9') && header[5] == 'a') {
		return IF_GIF;
	} else if (header[0] == 'R' && header[1] == 'I' && header[2] == 'F' && header[3] == 'F' &&
		header[8] == 'W' && header[9] == 'E' && header[10] == 'B' && header[11] == 'P') {
		return IF_WEBP;
	} else if ((header[0] == 0xff && header[1] == 0x0a) ||
		memcmp(header, "\x00\x00\x00\x0cJXL\x20\x0d\x0a\x87\x0a", 12) == 0) {
		return IF_JXL;
	} else if (!memcmp(header+4, "ftyp", 4)) {
		// https://github.com/strukturag/libheif/issues/83
		// https://github.com/strukturag/libheif/blob/ce1e4586b6222588c5afcd60c7ba9caa86bcc58c/libheif/heif.h#L602-L805

		// AV1: avif, avis
		if (!memcmp(header+8, "avi", 3))
			return IF_AVIF;
		// H265: heic, heix, hevc, hevx, heim, heis, hevm, hevs
		if (!memcmp(header+8, "hei", 3) || !memcmp(header+8, "hev", 3))
			return IF_HEIF;
		// Canon CR3
		if (!memcmp(header+8, "crx ", 4))
			return IF_CameraRAW;
	} else if (header[0] == 'q' && header[1] == 'o' && header[2] == 'i' && header[3] == 'f') {
		return IF_QOI;
	} else if (header[0] == '8' && header[1] == 'B' && header[2] == 'P' && header[3] == 'S') {
		return IF_PSD;
	} else if (nSize >= 4 && header[0] == 'D' && header[1] == 'D' && header[2] == 'S' && header[3] == ' ') {
		return IF_DDS;
	} else if (nSize >= 4 && header[0] == 0xd7 && header[1] == 0xcd && header[2] == 0xc6 && header[3] == 0x9a) {
		return IF_WMF;
	}

	// default fallback if no matches based on magic bytes
	EImageFormat eImageFormat = Helpers::GetImageFormat(sFileName);

	if (eImageFormat != IF_Unknown) {
		return eImageFormat;
	} else if (!memcmp(header+4, "ftyp", 4)) {
		// Unspecified encoding (possibly AVIF or HEIF): mif1, mif2, msf1, miaf, 1pic
		return IF_AVIF;
	} else if (!memcmp(header, "II*\0", 4) || !memcmp(header, "MM\0*", 4)) {
		// Must be checked after file extension to avoid classifying RAW as TIFF
		// A few RAW image formats use TIFF as the container
		// ex: CR2 - http://lclevy.free.fr/cr2/#key_info
		// ex: DNG - https://www.adobe.com/creativecloud/file-types/image/raw/dng-file.html#dng
		return IF_TIFF;
	} else if (nSize >= 4 && header[0] == 0x00 && header[1] == 0x00 && header[2] == 0x01 && header[3] == 0x00) {
		return IF_ICO;
	} else if (nSize >= 4 && header[0] == 0x01 && header[1] == 0x00 && header[2] == 0x00 && header[3] == 0x00) {
		return IF_EMF;
	}
	return IF_Unknown;
}

static EImageFormat GetBitmapFormat(Gdiplus::Bitmap * pBitmap) {
	GUID guid{ 0 };
	pBitmap->GetRawFormat(&guid);
	if (guid == Gdiplus::ImageFormatBMP) {
		return IF_WindowsBMP;
	} else if (guid == Gdiplus::ImageFormatPNG) {
		return IF_PNG;
	} else if (guid == Gdiplus::ImageFormatGIF) {
		return IF_GIF;
	} else if (guid == Gdiplus::ImageFormatTIFF) {
		return IF_TIFF;
	} else if (guid == Gdiplus::ImageFormatJPEG || guid == Gdiplus::ImageFormatEXIF) {
		return IF_JPEG;
	} else {
		return IF_Unknown;
	}
}

// Extracts the alpha plane from a 32bpp BGRA buffer before blending onto background color.
// Returns NULL if every pixel is fully opaque (0xFF), avoiding allocation for opaque images.
// Ownership: caller takes ownership of the returned new[] buffer (pass to CJPEGImage::SetOriginalAlpha).
static uint8* ExtractAlphaChannel(const uint32* pPixels, int nWidth, int nHeight) {
	if (pPixels == NULL || nWidth <= 0 || nHeight <= 0) {
		return NULL;
	}
	size_t nTotal = (size_t)nWidth * (size_t)nHeight;
	bool bHasTransparency = false;
	for (size_t i = 0; i < nTotal; i++) {
		if ((pPixels[i] & 0xFF000000u) != 0xFF000000u) {
			bHasTransparency = true;
			break;
		}
	}
	if (!bHasTransparency) {
		return NULL;
	}
	uint8* pAlpha = new(std::nothrow) uint8[nTotal];
	if (pAlpha == NULL) {
		return NULL;
	}
	for (size_t i = 0; i < nTotal; i++) {
		pAlpha[i] = (uint8)(pPixels[i] >> 24);
	}
	return pAlpha;
}

// Parses exact JFIF APP0 density fields from a JPEG buffer with strict bounds checks.
static bool ParseJFIFDensity(const void* pBuffer, int nSize, int& nUnits, int& nXDensity, int& nYDensity) {
	nUnits = 0;
	nXDensity = 0;
	nYDensity = 0;
	const uint8* p = (const uint8*)pBuffer;
	if (p == NULL || nSize < 18 || p[0] != 0xFF || p[1] != 0xD8) {
		return false;
	}
	int idx = 2;
	while (idx < nSize) {
		while (idx < nSize && p[idx] == 0xFF) idx++;
		if (idx >= nSize) return false;
		uint8 marker = p[idx++];
		if (marker == 0x00 || marker == 0xDA || marker == 0xD9) return false;
		if (marker == 0x01 || marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) continue;
		if (idx + 2 > nSize) return false;
		int segLen = ((int)p[idx] << 8) | p[idx + 1];
		if (segLen < 2 || idx + segLen > nSize) return false;
		if (marker == 0xE0 && segLen >= 16 && memcmp(p + idx + 2, "JFIF\0", 5) == 0) {
			int units = p[idx + 9];
			int xDen = ((int)p[idx + 10] << 8) | p[idx + 11];
			int yDen = ((int)p[idx + 12] << 8) | p[idx + 13];
			if ((units == 1 || units == 2) && xDen > 0 && yDen > 0) {
				nUnits = units;
				nXDensity = xDen;
				nYDensity = yDen;
				return true;
			}
			return false;
		}
		idx += segLen;
	}
	return false;
}

static CJPEGImage* ConvertGDIPlusBitmapToJPEGImage(Gdiplus::Bitmap* pBitmap, int nFrameIndex, void* pEXIFData,
	__int64 nJPEGHash, bool &isOutOfMemory, bool &isAnimatedGIF) {

	isOutOfMemory = false;
	isAnimatedGIF = false;
	if (pBitmap == NULL) {
		return NULL;
	}
	Gdiplus::Status lastStatus = pBitmap->GetLastStatus();
	if (lastStatus != Gdiplus::Ok) {
		isOutOfMemory = lastStatus == Gdiplus::OutOfMemory;
		return NULL;
	}

	if (pBitmap->GetWidth() > MAX_IMAGE_DIMENSION || pBitmap->GetHeight() > MAX_IMAGE_DIMENSION)
	{
		return NULL;
	}
	if ((double)pBitmap->GetWidth() * pBitmap->GetHeight() > MAX_IMAGE_PIXELS)
	{
		isOutOfMemory = true;
		return NULL;
	}

	EImageFormat eImageFormat = GetBitmapFormat(pBitmap);

	// Handle multiframe images.
	// Note that only the first frame dimension is looked at, it is unclear if GDI+ anyway supports image formats with more dimensions
	UINT nDimensions = pBitmap->GetFrameDimensionsCount();
	GUID* pDimensionIDs = new GUID[nDimensions];
	pBitmap->GetFrameDimensionsList(pDimensionIDs, nDimensions);
	int nFrameCount = (nDimensions == 0) ? 1 : pBitmap->GetFrameCount(&pDimensionIDs[0]);
	nFrameIndex = max(0, min(nFrameCount - 1, nFrameIndex));
	int nFrameTimeMs = 100;
	if (nFrameCount > 1) {
		isAnimatedGIF = eImageFormat == IF_GIF;
		int nTagFrameDelaySize = pBitmap->GetPropertyItemSize(PropertyTagFrameDelay);
		if (nTagFrameDelaySize > 0) {
			PropertyItem* pPropertyItem = (PropertyItem*)new char[nTagFrameDelaySize];
			if (pBitmap->GetPropertyItem(PropertyTagFrameDelay, nTagFrameDelaySize, pPropertyItem) == Gdiplus::Ok) {
				nFrameTimeMs = ((long*)pPropertyItem->value)[nFrameIndex] * 10;
			}
			delete[] pPropertyItem;
		}
		GUID pageGuid = (eImageFormat == IF_TIFF) ? FrameDimensionPage : FrameDimensionTime;
		pBitmap->SelectActiveFrame(&pageGuid, nFrameIndex);
	}
	delete[] pDimensionIDs;

	// If there is an alpha channel in the original file we must blit the image onto a background color offscreen
	// bitmap first to achieve proper rendering, while preserving the straight alpha plane for lossless save/crop.
	CJPEGImage* pJPEGImage = NULL;
	Gdiplus::PixelFormat pixelFormat = pBitmap->GetPixelFormat();
	bool bHasAlphaChannel = (pixelFormat & (PixelFormatAlpha | PixelFormatPAlpha)) != 0;
	COLORREF bkColor = CSettingsProvider::This().ColorTransparency();
	std::unique_ptr<uint8[]> pOrigAlpha;
	Gdiplus::Bitmap* pBmTarget = NULL;
	Gdiplus::Graphics* pBmGraphics = NULL;
	Gdiplus::Bitmap* pBitmapToUse;
	if (bHasAlphaChannel) {
		Gdiplus::Rect alphaRect(0, 0, pBitmap->GetWidth(), pBitmap->GetHeight());
		Gdiplus::BitmapData alphaData;
		if (pBitmap->LockBits(&alphaRect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &alphaData) == Gdiplus::Ok) {
			bool bAnyTransparent = false;
			const uint8* pSrcBase = (const uint8*)alphaData.Scan0;
			for (int y = 0; y < alphaRect.Height && !bAnyTransparent; y++) {
				const uint32* pRow = (const uint32*)(pSrcBase + (ptrdiff_t)y * alphaData.Stride);
				for (int x = 0; x < alphaRect.Width; x++) {
					if ((pRow[x] & 0xFF000000u) != 0xFF000000u) {
						bAnyTransparent = true;
						break;
					}
				}
			}
			if (bAnyTransparent) {
				size_t nTotal = (size_t)alphaRect.Width * (size_t)alphaRect.Height;
				uint8* pAlphaBuf = new(std::nothrow) uint8[nTotal];
				if (pAlphaBuf != NULL) {
					for (int y = 0; y < alphaRect.Height; y++) {
						const uint32* pRow = (const uint32*)(pSrcBase + (ptrdiff_t)y * alphaData.Stride);
						uint8* pDst = pAlphaBuf + (size_t)y * (size_t)alphaRect.Width;
						for (int x = 0; x < alphaRect.Width; x++) {
							pDst[x] = (uint8)(pRow[x] >> 24);
						}
					}
					pOrigAlpha.reset(pAlphaBuf);
				}
			}
			pBitmap->UnlockBits(&alphaData);
		}

		pBmTarget = new Gdiplus::Bitmap(pBitmap->GetWidth(), pBitmap->GetHeight(), PixelFormat32bppRGB);
		pBmGraphics = new Gdiplus::Graphics(pBmTarget);
		Gdiplus::SolidBrush bkBrush(Gdiplus::Color(GetRValue(bkColor), GetGValue(bkColor), GetBValue(bkColor)));
		pBmGraphics->FillRectangle(&bkBrush, 0, 0, pBmTarget->GetWidth(), pBmTarget->GetHeight());
		pBmGraphics->DrawImage(pBitmap, 0, 0, pBmTarget->GetWidth(), pBmTarget->GetHeight());
		pBitmapToUse = pBmTarget;
		if (pBmGraphics->GetLastStatus() == Gdiplus::OutOfMemory) {
			isOutOfMemory = true;
			delete pBmGraphics; delete pBmTarget;
			return NULL;
		}
	} else {
		pBitmapToUse = pBitmap;
	}

	Gdiplus::Rect bmRect(0, 0, pBitmap->GetWidth(), pBitmap->GetHeight());
	Gdiplus::BitmapData bmData;
	lastStatus = pBitmapToUse->LockBits(&bmRect, Gdiplus::ImageLockModeRead, PixelFormat32bppRGB, &bmData);
	if (lastStatus == Gdiplus::Ok) {
		assert(bmData.PixelFormat == PixelFormat32bppRGB);
		void* pDIB = CBasicProcessing::ConvertGdiplus32bppRGB(bmRect.Width, bmRect.Height, bmData.Stride, bmData.Scan0);
		if (pDIB != NULL) {
			pJPEGImage = new CJPEGImage(bmRect.Width, bmRect.Height, pDIB, pEXIFData, 4, nJPEGHash, eImageFormat,
				eImageFormat == IF_GIF && nFrameCount > 1, nFrameIndex, nFrameCount, nFrameTimeMs);
			if (pOrigAlpha) {
				pJPEGImage->SetOriginalAlpha(pOrigAlpha.release(), bkColor);
			}
			float fHRes = pBitmap->GetHorizontalResolution();
			float fVRes = pBitmap->GetVerticalResolution();
			if (fHRes > 0.5f && fVRes > 0.5f) {
				pJPEGImage->SetDensity(1, Helpers::RoundToInt(fHRes), Helpers::RoundToInt(fVRes));
			}
		}
		pBitmapToUse->UnlockBits(&bmData);
	} else if (lastStatus == Gdiplus::ValueOverflow) {
		isOutOfMemory = true;
	}

	if (pBmGraphics != NULL && pBmTarget != NULL) {
		delete pBmGraphics;
		delete pBmTarget;
	}

	pBitmap->GetLastStatus(); // reset status

	return pJPEGImage;
}

/////////////////////////////////////////////////////////////////////////////////////////////
// Public
/////////////////////////////////////////////////////////////////////////////////////////////

CImageLoadThread::CImageLoadThread(void) : CWorkThread(true) {
	m_pLastBitmap = NULL;
}

CImageLoadThread::~CImageLoadThread(void) {
	// Shutdown invariant: join the worker thread BEFORE deleting m_pLastBitmap.
	// Global static animated codec caches are cleared once in CJPEGProvider::~CJPEGProvider() after all workers exit.
	Terminate();
	DeleteCachedGDIBitmap();
}

void CImageLoadThread::DeleteGlobalDecoderCaches() {
	WebpReaderWriter::DeleteCache();
#ifndef WINXP
	PngReader::DeleteCache();
	UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);
	try {
		JxlReader::DeleteCache();
	} catch (...) {}
	try {
		AvifReader::DeleteCache();
	} catch (...) {}
	SetErrorMode(nPrevErrorMode);
#endif
}

int CImageLoadThread::AsyncLoad(LPCTSTR strFileName, int nFrameIndex, const CProcessParams & processParams, HWND targetWnd, HANDLE eventFinished) {
	CRequest* pRequest = new CRequest(strFileName, nFrameIndex, targetWnd, processParams, eventFinished);
	// Snapshot handle before ProcessAsync transfers ownership to the worker thread
	int nHandle = pRequest->RequestHandle;

	ProcessAsync(pRequest);

	return nHandle;
}

CImageData CImageLoadThread::GetLoadedImage(int nHandle) {
	Helpers::CAutoCriticalSection criticalSection(m_csList);
	CJPEGImage* imageFound = NULL;
	bool bFailedMemory = false;
	bool bFailedException = false;
	std::list<CRequestBase*>::iterator iter;
	for (iter = m_requestList.begin( ); iter != m_requestList.end( ); iter++ ) {
		if ((*iter)->Type != 0) {
			continue; // Do not cast CReleaseFileRequest* to CRequest*
		}
		CRequest* pRequest = (CRequest*)(*iter);
		if (pRequest->Processed.load(std::memory_order_acquire) && !pRequest->Deleted.load(std::memory_order_acquire) && pRequest->RequestHandle == nHandle) {
			// Transfer ownership of Image out of CRequest so ~CRequest() will not double-free it
			imageFound = pRequest->Image;
			pRequest->Image = NULL;
			bFailedMemory = pRequest->OutOfMemory;
			bFailedException = pRequest->ExceptionError;
			// only mark as deleted
			pRequest->Deleted.store(true, std::memory_order_release);
			break;
		}
	}
	return CImageData(imageFound, bFailedMemory, bFailedException);
}

void CImageLoadThread::ReleaseFile(LPCTSTR strFileName) {
	CReleaseFileRequest* pRequest = new CReleaseFileRequest(strFileName);
	ProcessAndWait(pRequest);
}

/////////////////////////////////////////////////////////////////////////////////////////////
// Protected
/////////////////////////////////////////////////////////////////////////////////////////////

// Called on the processing thread
void CImageLoadThread::ProcessRequest(CRequestBase& request) {
	if (m_bTerminate.load(std::memory_order_acquire)) {
		return;
	}
	if (request.Type == CReleaseFileRequest::ReleaseFileRequest) {
		CReleaseFileRequest& rq = (CReleaseFileRequest&)request;
		if (rq.FileName == m_sLastFileName) {
			DeleteCachedGDIBitmap();
		}
		WebpReaderWriter::DeleteCacheIfFile(rq.FileName);
#ifndef WINXP
		PngReader::DeleteCacheIfFile(rq.FileName);
		UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);
		try {
			JxlReader::DeleteCacheIfFile(rq.FileName);
		} catch (...) {}
		try {
			AvifReader::DeleteCacheIfFile(rq.FileName);
		} catch (...) {}
		SetErrorMode(nPrevErrorMode);
#endif
		return;
	}

	CRequest& rq = (CRequest&)request;
	double dStartTime = Helpers::GetExactTickCount(); 
	// Get image format and read the image.
	// Only clear per-thread m_pLastBitmap here; global animated decoder caches are file-keyed
	// so sibling read-ahead threads loading other formats never clobber an active animation.
	switch (GetImageFormat(rq.FileName)) {
		case IF_JPEG :
			DeleteCachedGDIBitmap();
			ProcessReadJPEGRequest(&rq);
			break;
		case IF_WindowsBMP :
			DeleteCachedGDIBitmap();
			ProcessReadBMPRequest(&rq);
			break;
		case IF_TGA :
			DeleteCachedGDIBitmap();
			ProcessReadTGARequest(&rq);
			break;
		case IF_WEBP:
			DeleteCachedGDIBitmap();
			ProcessReadWEBPRequest(&rq);
			break;
		case IF_PNG:
			DeleteCachedGDIBitmap();
			ProcessReadPNGRequest(&rq);
			break;
#ifndef WINXP
		case IF_JXL:
			DeleteCachedGDIBitmap();
			ProcessReadJXLRequest(&rq);
			break;
		case IF_AVIF:
			DeleteCachedGDIBitmap();
			ProcessReadAVIFRequest(&rq);
			break;
		case IF_HEIF:
			DeleteCachedGDIBitmap();
			ProcessReadHEIFRequest(&rq);
			break;
		case IF_PSD:
			DeleteCachedGDIBitmap();
			ProcessReadPSDRequest(&rq);
			break;
		case IF_CameraRAW:
			DeleteCachedGDIBitmap();
			ProcessReadRAWRequest(&rq);
			break;
		case IF_SVG:
			DeleteCachedGDIBitmap();
			ProcessReadSVGRequest(&rq);
			break;
#endif
		case IF_QOI:
			DeleteCachedGDIBitmap();
			ProcessReadQOIRequest(&rq);
			break;
		case IF_DDS:
			DeleteCachedGDIBitmap();
			ProcessReadDDSRequest(&rq);
			break;
		case IF_WIC:
			DeleteCachedGDIBitmap();
			ProcessReadWICRequest(&rq);
			break;
		default:
			// try with GDI+
			ProcessReadGDIPlusRequest(&rq);
			break;
	}
	// then process the image if read was successful
	if (rq.Image != NULL) {
		rq.Image->SetLoadTickCount(Helpers::GetExactTickCount() - dStartTime); 
		if (!ProcessImageAfterLoad(&rq)) {
			delete rq.Image;
			rq.Image = NULL;
			rq.OutOfMemory = true;
		}
	}
}

// Called on the processing thread
void CImageLoadThread::AfterFinishProcess(CRequestBase& request) {
	if (request.Type == CReleaseFileRequest::ReleaseFileRequest) {
		return;
	}

	CRequest& rq = (CRequest&)request;
	if (rq.TargetWnd != NULL) {
		// post message to window that request has been processed
		::PostMessage(rq.TargetWnd, WM_IMAGE_LOAD_COMPLETED, 0, rq.RequestHandle);
	}
}

/////////////////////////////////////////////////////////////////////////////////////////////
// Private
/////////////////////////////////////////////////////////////////////////////////////////////

static void LimitOffsets(CPoint& offsets, CSize clippingSize, const CSize & imageSize) {
	int nMaxOffsetX = (imageSize.cx - clippingSize.cx)/2;
	nMaxOffsetX = max(0, nMaxOffsetX);
	int nMaxOffsetY = (imageSize.cy - clippingSize.cy)/2;
	nMaxOffsetY = max(0, nMaxOffsetY);
	offsets.x = max(-nMaxOffsetX, min(+nMaxOffsetX, offsets.x));
	offsets.y = max(-nMaxOffsetY, min(+nMaxOffsetY, offsets.y));
}

void CImageLoadThread::DeleteCachedGDIBitmap() {
	if (m_pLastBitmap != NULL) {
		delete m_pLastBitmap;
	}
	m_pLastBitmap = NULL;
	m_sLastFileName.Empty();
}

// Alpha-blend an AABBGGRR pixel array against a background color (AABBGGRR ピクセル列のアルファ値を背景色へ乗算する)
// Process images >= 100k pixels in parallel strips using up to 8 threads (10 万ピクセル以上は最大 8 スレッドで並列処理)
static void AlphaBlendBackgroundParallel(uint32* pImage32, int nTotalPixels) {
	COLORREF bgColor = CSettingsProvider::This().ColorTransparency();

	// Use single-threaded path for small images (ピクセル数が少ない場合はシングルスレッド処理)
	const int MIN_PIXELS_FOR_PARALLEL = 100000; // Single-threaded below 100k pixels (10 万ピクセル未満はシングルスレッド)
	if (nTotalPixels < MIN_PIXELS_FOR_PARALLEL) {
		for (int i = 0; i < nTotalPixels; i++)
			pImage32[i] = Helpers::AlphaBlendBackground(pImage32[i], bgColor);
		return;
	}

	// Multi-threaded parallel processing (マルチスレッド並列処理)
	int nNumCores = CSettingsProvider::This().NumberOfCoresToUse();
	int nThreads = min(nNumCores, 8); // Cap at 8 threads (最大 8 スレッド)

	// Partition pixel range into strips across worker threads (ストリップ分割)
	int nPixelsPerThread = (nTotalPixels + nThreads - 1) / nThreads;

	std::vector<std::thread> threads;
	for (int t = 0; t < nThreads; t++) {
		int startIdx = t * nPixelsPerThread;
		int endIdx = min(startIdx + nPixelsPerThread, nTotalPixels);
		if (startIdx >= nTotalPixels) break;

		threads.emplace_back([pImage32, startIdx, endIdx, bgColor]() {
			for (int i = startIdx; i < endIdx; i++) {
				pImage32[i] = Helpers::AlphaBlendBackground(pImage32[i], bgColor);
			}
		});
	}

	// Wait for all worker threads to finish (全スレッドの完了を待機)
	for (auto& th : threads) {
		th.join();
	}
}

// Diagnostic trace log appended to %TEMP%\jpegview-nt-trace.log (診断トレースログ)
static void TraceLog(const char* fmt, ...) {
	char msg[512];
	va_list args;
	va_start(args, fmt);
	_vsnprintf_s(msg, sizeof(msg), _TRUNCATE, fmt, args);
	va_end(args);

	char path[MAX_PATH];
	GetTempPathA(MAX_PATH, path);
	strcat_s(path, "jpegview-nt-trace.log");
	FILE* f = nullptr;
	fopen_s(&f, path, "a");
	if (f) { fputs(msg, f); fputc('\n', f); fclose(f); }
}

void CImageLoadThread::ProcessReadJPEGRequest(CRequest * request) {
	char mbFileName[512] = {};
	WideCharToMultiByte(CP_UTF8, 0, request->FileName, -1, mbFileName, sizeof(mbFileName)-1, nullptr, nullptr);
	TraceLog("[JPEG] START: %s", mbFileName);

	HANDLE hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		TraceLog("[JPEG] CreateFile FAILED");
		return;
	}

	HGLOBAL hFileBuffer = NULL;
	void* pBuffer = NULL;
	try {
		// Don't read too huge files
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_JPEG_FILE_SIZE) {
			request->OutOfMemory = true;
			::CloseHandle(hFile);
			return;
		}
		hFileBuffer  = ::GlobalAlloc(GMEM_MOVEABLE, nFileSize);
		pBuffer = (hFileBuffer == NULL) ? NULL : ::GlobalLock(hFileBuffer);
		if (pBuffer == NULL) {
			if (hFileBuffer) ::GlobalFree(hFileBuffer);
			request->OutOfMemory = true;
			::CloseHandle(hFile);
			return;
		}
		unsigned int nNumBytesRead;
		if (::ReadFile(hFile, pBuffer, nFileSize, (LPDWORD) &nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
			bool bUseGDIPlus = CSettingsProvider::This().ForceGDIPlus();
			if (bUseGDIPlus) {
				IStream* pStream = NULL;
				if (::CreateStreamOnHGlobal(hFileBuffer, FALSE, &pStream) == S_OK) {
					Gdiplus::Bitmap* pBitmap = Gdiplus::Bitmap::FromStream(pStream, CSettingsProvider::This().UseEmbeddedColorProfiles());
					bool isOutOfMemory, isAnimatedGIF;
					request->Image = ConvertGDIPlusBitmapToJPEGImage(pBitmap, 0, Helpers::FindEXIFBlock(pBuffer, nFileSize),
						Helpers::CalculateJPEGFileHash(pBuffer, nFileSize), isOutOfMemory, isAnimatedGIF);
					request->OutOfMemory = request->Image == NULL && isOutOfMemory;
					if (request->Image != NULL) {
						request->Image->SetJPEGComment(Helpers::GetJPEGComment(pBuffer, nFileSize));
						request->Image->SetJPEGQuality(TurboJpeg::EstimateQuality(pBuffer, (int)nFileSize));
						int nUnits = 0, nXDen = 0, nYDen = 0;
						if (ParseJFIFDensity(pBuffer, (int)nFileSize, nUnits, nXDen, nYDen)) {
							request->Image->SetDensity(nUnits, nXDen, nYDen);
						}
					}
					pStream->Release();
					delete pBitmap;
				} else {
					request->OutOfMemory = true;
				}
			}
			if (!bUseGDIPlus || request->OutOfMemory) {
				int nWidth, nHeight, nBPP;
				int nDensityUnits = 0, nXDensity = 0, nYDensity = 0;
				TJSAMP eChromoSubSampling;
				bool bOutOfMemory;
				// int nTicks = ::GetTickCount();

				TraceLog("[JPEG] calling TurboJpeg::ReadImage  filesize=%lld", nFileSize);
				void* pPixelData = TurboJpeg::ReadImage(nWidth, nHeight, nBPP, eChromoSubSampling, bOutOfMemory, pBuffer, nFileSize,
					&nDensityUnits, &nXDensity, &nYDensity);
				TraceLog("[JPEG] TurboJpeg done  pPixels=%p w=%d h=%d bpp=%d subsamp=%d oom=%d",
					pPixelData, nWidth, nHeight, nBPP, (int)eChromoSubSampling, (int)bOutOfMemory);

				/*
				TCHAR buffer[20];
				_stprintf_s(buffer, 20, _T("%d"), ::GetTickCount() - nTicks);
				::MessageBox(NULL, CString(_T("Elapsed ticks: ")) + buffer, _T("Time"), MB_OK);
				*/

				// Color and b/w JPEG is supported
				if (pPixelData != NULL && (nBPP == 3 || nBPP == 1)) {
					void* pEXIF = Helpers::FindEXIFBlock(pBuffer, nFileSize);
					TraceLog("[JPEG] FindEXIFBlock=%p  calling CJPEGImage ctor", pEXIF);
					request->Image = new CJPEGImage(nWidth, nHeight, pPixelData,
						pEXIF, nBPP,
						Helpers::CalculateJPEGFileHash(pBuffer, nFileSize), IF_JPEG, false, 0, 1, 0);
					TraceLog("[JPEG] CJPEGImage ctor done  image=%p", request->Image);
					request->Image->SetJPEGComment(Helpers::GetJPEGComment(pBuffer, nFileSize));
					request->Image->SetJPEGChromoSampling(eChromoSubSampling);
					request->Image->SetJPEGQuality(TurboJpeg::EstimateQuality(pBuffer, (int)nFileSize));
					request->Image->SetDensity(nDensityUnits, nXDensity, nYDensity);
					TraceLog("[JPEG] image setup complete");
				} else if (bOutOfMemory) {
					TraceLog("[JPEG] OutOfMemory");
					request->OutOfMemory = true;
				} else {
					// failed, try GDI+
					TraceLog("[JPEG] TurboJpeg failed -> GDI+ fallback");
					delete[] pPixelData;
					ProcessReadGDIPlusRequest(request);
					TraceLog("[JPEG] GDI+ done  image=%p", request->Image);
				}
			}
		}
	} catch (...) {
		TraceLog("[JPEG] EXCEPTION CAUGHT in ProcessReadJPEGRequest");
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
	TraceLog("[JPEG] END");
	::CloseHandle(hFile);
	if (pBuffer) ::GlobalUnlock(hFileBuffer);
	if (hFileBuffer) ::GlobalFree(hFileBuffer);
}


void CImageLoadThread::ProcessReadBMPRequest(CRequest * request) {
	bool bOutOfMemory;
	request->Image = CReaderBMP::ReadBmpImage(request->FileName, bOutOfMemory);
	if (bOutOfMemory) {
		request->OutOfMemory = true;
	} else if (request->Image == NULL) {
		// probably one of the bitmap formats that can not be read directly, try with GDI+
		ProcessReadGDIPlusRequest(request);
	}
}

void CImageLoadThread::ProcessReadTGARequest(CRequest * request) {
	bool bOutOfMemory;
	request->Image = CReaderTGA::ReadTgaImage(request->FileName, CSettingsProvider::This().ColorTransparency(), bOutOfMemory);
	if (bOutOfMemory) {
		request->OutOfMemory = true;
	}
}

void CImageLoadThread::ProcessReadWEBPRequest(CRequest * request) {
	int nWidth = 0, nHeight = 0, nBPP = 0;
	bool bHasAnimation = false;
	int nFrameCount = 1;
	int nFrameTimeMs = 0;
	void* pEXIFData = NULL;

	// Fast path: decode directly from cached animated WebP decoder without reopening file.
	uint8* pPixelData = (uint8*)WebpReaderWriter::ReadCachedImage(
		request->FileName, request->FrameIndex, nWidth, nHeight, nBPP, bHasAnimation, nFrameCount, nFrameTimeMs, pEXIFData, request->OutOfMemory);
	if (pPixelData != NULL && nBPP == 4) {
		COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
		std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
		AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
		request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, nBPP, 0, IF_WEBP, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
		if (pOrigAlpha) {
			request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
		}
		free(pEXIFData);
		return;
	}
	delete[] pPixelData;
	pPixelData = NULL;
	free(pEXIFData);
	pEXIFData = NULL;
	if (request->OutOfMemory) {
		return;
	}

	HANDLE hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return;
	}
	char* pBuffer = NULL;
	try {
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_WEBP_FILE_SIZE) {
			request->OutOfMemory = true;
		} else if (nFileSize > 0) {
			pBuffer = new(std::nothrow) char[(size_t)nFileSize];
			if (pBuffer == NULL) {
				request->OutOfMemory = true;
			} else {
				unsigned int nNumBytesRead = 0;
				if (::ReadFile(hFile, pBuffer, (DWORD)nFileSize, (LPDWORD)&nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
					pPixelData = (uint8*)WebpReaderWriter::ReadImage(nWidth, nHeight, nBPP, bHasAnimation, nFrameCount, nFrameTimeMs, pEXIFData,
						request->OutOfMemory, request->FileName, request->FrameIndex, pBuffer, (int)nFileSize);
					if (pPixelData && nBPP == 4) {
						// Capture straight alpha before compositing onto background color (NULL when fully opaque)
						COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
						std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
						// Multiply alpha value into each AABBGGRR pixel
						AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);

						request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, nBPP, 0, IF_WEBP, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
						if (pOrigAlpha) {
							request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
						}
						free(pEXIFData);
					} else {
						delete[] pPixelData;
						free(pEXIFData);
					}
				}
			}
		}
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
	}
	::CloseHandle(hFile);
	delete[] pBuffer;
}

#ifndef WINXP
void CImageLoadThread::ProcessReadPNGRequest(CRequest* request) {
	bool bUseGDIPlus = CSettingsProvider::This().ForceGDIPlus();
	int nWidth = 0, nHeight = 0, nBPP = 0, nFrameCount = 1, nFrameTimeMs = 0;
	bool bHasAnimation = false;
	uint8* pPixelData = NULL;
	void* pEXIFData = NULL;

	// Fast path: decode directly from cached APNG decoder without reopening file.
	if (!bUseGDIPlus) {
		pPixelData = (uint8*)PngReader::ReadCachedImage(request->FileName, request->FrameIndex,
			nWidth, nHeight, nBPP, bHasAnimation, nFrameCount, nFrameTimeMs, pEXIFData, request->OutOfMemory);
		if (pPixelData != NULL) {
			COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
			std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
			AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
			request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, 4, 0, IF_PNG, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
			if (pOrigAlpha) {
				request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
			}
			free(pEXIFData);
			return;
		}
		free(pEXIFData);
		pEXIFData = NULL;
		if (request->OutOfMemory) {
			return;
		}
	}

	HANDLE hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return;
	}
	HGLOBAL hFileBuffer = NULL;
	void* pBuffer = NULL;
	try {
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_PNG_FILE_SIZE) {
			request->OutOfMemory = true;
		} else if (nFileSize > 0) {
			hFileBuffer = ::GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)nFileSize);
			pBuffer = (hFileBuffer == NULL) ? NULL : ::GlobalLock(hFileBuffer);
			if (pBuffer == NULL) {
				request->OutOfMemory = true;
			} else {
				unsigned int nNumBytesRead = 0;
				if (::ReadFile(hFile, pBuffer, (DWORD)nFileSize, (LPDWORD)&nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
					if (!bUseGDIPlus || PngReader::MustUseLibpng(pBuffer, (size_t)nFileSize)) {
						pPixelData = (uint8*)PngReader::ReadImage(nWidth, nHeight, nBPP, bHasAnimation, nFrameCount, nFrameTimeMs,
							pEXIFData, request->OutOfMemory, request->FileName, request->FrameIndex, pBuffer, (size_t)nFileSize);
					}

					if (pPixelData != NULL) {
						// Capture straight alpha before compositing onto background color (NULL when fully opaque)
						COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
						std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
						// Multiply alpha value into each AABBGGRR pixel
						AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);

						request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, 4, 0, IF_PNG, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
						if (pOrigAlpha) {
							request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
						}
					} else if (!request->OutOfMemory) {
						IStream* pStream = NULL;
						if (::CreateStreamOnHGlobal(hFileBuffer, FALSE, &pStream) == S_OK) {
							Gdiplus::Bitmap* pBitmap = Gdiplus::Bitmap::FromStream(pStream, CSettingsProvider::This().UseEmbeddedColorProfiles());
							bool isOutOfMemory = false, isAnimatedGIF = false;
							pEXIFData = PngReader::GetEXIFBlock(pBuffer, (size_t)nFileSize);
							request->Image = ConvertGDIPlusBitmapToJPEGImage(pBitmap, 0, pEXIFData, 0, isOutOfMemory, isAnimatedGIF);
							request->OutOfMemory = request->Image == NULL && isOutOfMemory;
							pStream->Release();
							delete pBitmap;
						} else {
							request->OutOfMemory = true;
						}
					}
					free(pEXIFData);
				}
			}
		}
	}
	catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
	::CloseHandle(hFile);
	if (pBuffer) ::GlobalUnlock(hFileBuffer);
	if (hFileBuffer) ::GlobalFree(hFileBuffer);
}
#endif

#ifndef WINXP
void CImageLoadThread::ProcessReadJXLRequest(CRequest* request) {
	int nWidth = 0, nHeight = 0, nBPP = 0, nFrameCount = 1, nFrameTimeMs = 0;
	bool bHasAnimation = false;
	void* pEXIFData = NULL;
	UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);

	try {
		// Fast path: decode directly from cached animated JXL decoder without reopening file.
		uint8* pPixelData = (uint8*)JxlReader::ReadCachedImage(
			request->FileName, nWidth, nHeight, nBPP, bHasAnimation, nFrameCount, nFrameTimeMs, pEXIFData, request->OutOfMemory);
		if (pPixelData != NULL) {
			COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
			std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
			AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
			request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, 4, 0, IF_JXL, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
			if (pOrigAlpha) {
				request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
			}
			free(pEXIFData);
			SetErrorMode(nPrevErrorMode);
			return;
		}
		free(pEXIFData);
		pEXIFData = NULL;
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
		SetErrorMode(nPrevErrorMode);
		return;
	}

	if (request->OutOfMemory) {
		SetErrorMode(nPrevErrorMode);
		return;
	}

	HANDLE hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		SetErrorMode(nPrevErrorMode);
		return;
	}
	char* pBuffer = NULL;
	try {
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_JXL_FILE_SIZE) {
			request->OutOfMemory = true;
		} else if (nFileSize > 0) {
			pBuffer = new(std::nothrow) char[(size_t)nFileSize];
			if (pBuffer == NULL) {
				request->OutOfMemory = true;
			} else {
				unsigned int nNumBytesRead = 0;
				if (::ReadFile(hFile, pBuffer, (DWORD)nFileSize, (LPDWORD)&nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
					uint8* pPixelData = (uint8*)JxlReader::ReadImage(nWidth, nHeight, nBPP, bHasAnimation, nFrameCount, nFrameTimeMs,
						pEXIFData, request->OutOfMemory, request->FileName, pBuffer, (int)nFileSize);
					if (pPixelData != NULL) {
						// Capture straight alpha before compositing onto background color (NULL when fully opaque)
						COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
						std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
						// Multiply alpha value into each AABBGGRR pixel
						AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);

						request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, 4, 0, IF_JXL, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
						if (pOrigAlpha) {
							request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
						}
						free(pEXIFData);
					}
				}
			}
		}
	}
	catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
	SetErrorMode(nPrevErrorMode);
	::CloseHandle(hFile);
	// JxlReader copies the compressed bytes into cache.file_data, so pBuffer is always owned here.
	delete[] pBuffer;
}
#endif

#ifndef WINXP
void CImageLoadThread::ProcessReadAVIFRequest(CRequest* request) {
	bool bSuccess = false;
	int nWidth = 0, nHeight = 0, nBPP = 0, nFrameCount = 1, nFrameTimeMs = 0;
	bool bHasAnimation = false;
	void* pEXIFData = NULL;
	UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);

	try {
		// Fast path: decode directly from cached animated AVIF decoder without reopening file.
		uint8* pPixelData = (uint8*)AvifReader::ReadCachedImage(
			request->FileName, nWidth, nHeight, nBPP, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs, pEXIFData, request->OutOfMemory);
		if (pPixelData != NULL) {
			COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
			std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
			AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
			request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, 4, 0, IF_AVIF, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
			if (pOrigAlpha) {
				request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
			}
			free(pEXIFData);
			SetErrorMode(nPrevErrorMode);
			return;
		}
		free(pEXIFData);
		pEXIFData = NULL;
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
		SetErrorMode(nPrevErrorMode);
		return;
	}

	if (request->OutOfMemory) {
		SetErrorMode(nPrevErrorMode);
		return;
	}

	HANDLE hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		SetErrorMode(nPrevErrorMode);
		return;
	}
	char* pBuffer = NULL;
	try {
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_HEIF_FILE_SIZE) {
			request->OutOfMemory = true;
		} else if (nFileSize > 0) {
			pBuffer = new(std::nothrow) char[(size_t)nFileSize];
			if (pBuffer == NULL) {
				request->OutOfMemory = true;
			} else {
				unsigned int nNumBytesRead = 0;
				if (::ReadFile(hFile, pBuffer, (DWORD)nFileSize, (LPDWORD)&nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
					uint8* pPixelData = (uint8*)AvifReader::ReadImage(nWidth, nHeight, nBPP, bHasAnimation, request->FrameIndex,
						nFrameCount, nFrameTimeMs, pEXIFData, request->OutOfMemory, request->FileName, pBuffer, (int)nFileSize);
					if (pPixelData != NULL) {
						// Capture straight alpha before compositing onto background color (NULL when fully opaque)
						COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
						std::unique_ptr<uint8[]> pOrigAlpha(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
						// Multiply alpha value into each AABBGGRR pixel
						AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);

						request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, 4, 0, IF_AVIF, bHasAnimation, request->FrameIndex, nFrameCount, nFrameTimeMs);
						if (pOrigAlpha) {
							request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
						}
						free(pEXIFData);
						bSuccess = true;
					}
				}
			}
		}
	}
	catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
	SetErrorMode(nPrevErrorMode);
	::CloseHandle(hFile);
	delete[] pBuffer;
	if (!bSuccess)
		return ProcessReadHEIFRequest(request);
}
#endif

#ifndef WINXP
void CImageLoadThread::ProcessReadHEIFRequest(CRequest* request) {
	HANDLE hFile;
	hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return;
	}
	char* pBuffer = NULL;
	bool bFallbackToWIC = false;
	bool bDllLoadFailure = false;
	UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);
	try {
		unsigned int nNumBytesRead;
		// Don't read too huge files
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_HEIF_FILE_SIZE) {
			request->OutOfMemory = true;
			::CloseHandle(hFile);
			return;
		}

		pBuffer = new(std::nothrow) char[nFileSize];
		if (pBuffer == NULL) {
			request->OutOfMemory = true;
			::CloseHandle(hFile);
			return;
		}
		if (::ReadFile(hFile, pBuffer, nFileSize, (LPDWORD)&nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
			int nWidth, nHeight, nBPP, nFrameCount, nFrameTimeMs;
			nFrameCount = 1;
			nFrameTimeMs = 0;
			void* pEXIFData;
			uint8* pPixelData = (uint8*)HeifReader::ReadImage(nWidth, nHeight, nBPP, nFrameCount, pEXIFData, request->OutOfMemory, request->FrameIndex, pBuffer, nFileSize);
			if (pPixelData != NULL) {
				std::unique_ptr<uint8[]> pOrigAlpha;
				COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
				if (nBPP == 4) {
					// Capture straight alpha before compositing onto background color (NULL when fully opaque)
					pOrigAlpha.reset(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
					// Multiply alpha value into each AABBGGRR pixel
					AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
				}

				request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, pEXIFData, nBPP, 0, IF_HEIF, false, request->FrameIndex, nFrameCount, nFrameTimeMs);
				if (pOrigAlpha) {
					request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
				}
				free(pEXIFData);
			}
		}
	} catch(heif::Error he) {
		OutputDebugStringA("[JPEGView] HEIF decode heif::Error: ");
		OutputDebugStringA(he.get_message().c_str());
		OutputDebugStringA(", falling back to WIC\n");
		delete request->Image;
		request->Image = NULL;
		bFallbackToWIC = true;
	} catch (...) {
		OutputDebugStringA("[JPEGView] HEIF exception (non-heif::Error), falling back to WIC\n");
		delete request->Image;
		request->Image = NULL;
		bFallbackToWIC = true;
		bDllLoadFailure = true;
	}
	SetErrorMode(nPrevErrorMode);
	::CloseHandle(hFile);
	delete[] pBuffer;

	// Fall back to WIC if libheif decoding fails (libheif デコード失敗時、WIC 経由で再試行)
	if (bFallbackToWIC) {
		ProcessReadWICRequest(request);
		if (request->Image == NULL && bDllLoadFailure) {
			request->ExceptionError = true;
		}
	}
}

void CImageLoadThread::ProcessReadPSDRequest(CRequest* request) {
	request->Image = PsdReader::ReadImage(request->FileName, request->OutOfMemory);
	if (request->Image == NULL && !request->OutOfMemory) {
		request->Image = PsdReader::ReadThumb(request->FileName, request->OutOfMemory);
	}
}

#endif

void CImageLoadThread::ProcessReadQOIRequest(CRequest* request) {
	HANDLE hFile;
	hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return;
	}
	char* pBuffer = NULL;
	try {
		unsigned int nNumBytesRead;
		// Don't read too huge files
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_PNG_FILE_SIZE) {
			request->OutOfMemory = true;
			::CloseHandle(hFile);
			return;
		}

		pBuffer = new(std::nothrow) char[nFileSize];
		if (pBuffer == NULL) {
			request->OutOfMemory = true;
			::CloseHandle(hFile);
			return;
		}
		if (::ReadFile(hFile, pBuffer, nFileSize, (LPDWORD)&nNumBytesRead, NULL) && nNumBytesRead == nFileSize) {
			int nWidth, nHeight, nBPP;
			void* pPixelData = QoiReaderWriter::ReadImage(nWidth, nHeight, nBPP, request->OutOfMemory, pBuffer, nFileSize);
			if (pPixelData != NULL) {
				std::unique_ptr<uint8[]> pOrigAlpha;
				COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
				if (nBPP == 4) {
					// Capture straight alpha before compositing onto background color (NULL when fully opaque)
					pOrigAlpha.reset(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
					// Multiply alpha value into each AABBGGRR pixel
					AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
				}
				request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, NULL, nBPP, 0, IF_QOI, false, 0, 1, 0);
				if (pOrigAlpha) {
					request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
				}
			}
		}
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
	::CloseHandle(hFile);
	delete[] pBuffer;
}

void CImageLoadThread::ProcessReadRAWRequest(CRequest * request) {
	bool bOutOfMemory = false;
	try {
		int fullsize = CSettingsProvider::This().DisplayFullSizeRAW();

#ifndef WINXP
		// Try with libraw
		UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);
		try {
			if (fullsize == 2 || fullsize == 3) {
				request->Image = RawReader::ReadImage(request->FileName, bOutOfMemory, fullsize == 2);
			}
			if (request->Image == NULL) {
				request->Image = RawReader::ReadImage(request->FileName, bOutOfMemory, fullsize == 0 || fullsize == 3);
			}
		} catch (...) {
			// libraw.dll not found or VC++ Runtime not installed
		}
		SetErrorMode(nPrevErrorMode);
#else
		fullsize = fullsize == 1;

		// Try with dcraw_mod (WINXP only: dcraw is unmaintained and has known memory-safety bugs such as CVE-2018-19655)
		if (request->Image == NULL && fullsize != 1 && fullsize != 2) {
			request->Image = CReaderRAW::ReadRawImage(request->FileName, bOutOfMemory);
		}
#endif
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
	}
	if (bOutOfMemory) {
		request->OutOfMemory = true;
	}
}

void CImageLoadThread::ProcessReadGDIPlusRequest(CRequest * request) {
	const wchar_t* sFileName;
	sFileName = (const wchar_t*)request->FileName;

	Gdiplus::Bitmap* pBitmap = NULL;
	if (sFileName == m_sLastFileName) {
		pBitmap = m_pLastBitmap;
	} else {
		DeleteCachedGDIBitmap();
		m_pLastBitmap = pBitmap = new Gdiplus::Bitmap(sFileName, CSettingsProvider::This().UseEmbeddedColorProfiles());
		m_sLastFileName = sFileName;
	}
	bool isOutOfMemory, isAnimatedGIF;
	request->Image = ConvertGDIPlusBitmapToJPEGImage(pBitmap, request->FrameIndex, NULL, 0, isOutOfMemory, isAnimatedGIF);
	request->OutOfMemory = request->Image == NULL && isOutOfMemory;
	if (request->OutOfMemory && GetBitmapFormat(pBitmap) == IF_TIFF) {
		DeleteCachedGDIBitmap();
		return ProcessReadWICRequest(request);
	}
	if (!isAnimatedGIF) {
		DeleteCachedGDIBitmap();
	}
}

static unsigned char* alloc(size_t sizeInBytes) {
	return new(std::nothrow) unsigned char[sizeInBytes];
}

static void dealloc(unsigned char* buffer) {
	delete[] buffer;
}

typedef unsigned char* Allocator(size_t sizeInBytes);
typedef void Deallocator(unsigned char* buffer);

__declspec(dllimport) unsigned char* __stdcall LoadImageWithWIC(LPCWSTR fileName, Allocator* allocator, Deallocator* deallocator,
	unsigned int* width, unsigned int* height);

#ifndef WINXP

void CImageLoadThread::ProcessReadSVGRequest(CRequest* request) {
	HANDLE hFile = ::CreateFile(request->FileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE) return;

	UINT nPrevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);
	try {
		long long nFileSize = Helpers::GetFileSize(hFile);
		if (nFileSize > MAX_SVG_FILE_SIZE) {
			request->OutOfMemory = true;
		} else {
			// Read entire file into memory (ファイル全体をメモリに読み込む)
			unsigned char* fileBuffer = new unsigned char[(size_t)nFileSize];
			DWORD bytesRead = 0;
			if (!::ReadFile(hFile, fileBuffer, (DWORD)nFileSize, &bytesRead, NULL) || bytesRead != nFileSize) {
				delete[] fileBuffer;
				::CloseHandle(hFile);
				SetErrorMode(nPrevErrorMode);
				return;
			}

			int nWidth, nHeight, nBPP;
			uint8* pPixelData = (uint8*)SvgReader::ReadImage(
				nWidth, nHeight, nBPP,
				request->OutOfMemory, fileBuffer, (int)nFileSize);
			delete[] fileBuffer;

			if (pPixelData != NULL) {
				// frame_index=0, frame_count=1
				request->Image = new CJPEGImage(
					nWidth, nHeight, pPixelData, NULL, nBPP, 0,
					IF_SVG, false, 0, 1, 0);
			}
		}
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
	SetErrorMode(nPrevErrorMode);
	::CloseHandle(hFile);
}

#endif // WINXP

void CImageLoadThread::ProcessReadWICRequest(CRequest* request) {
	const wchar_t* sFileName;
	sFileName = (const wchar_t*)request->FileName;

	try {
		uint32 nWidth, nHeight;
		unsigned char* pDIB = LoadImageWithWIC(sFileName, &alloc, &dealloc, &nWidth, &nHeight);
		if (pDIB != NULL) {
			request->Image = new CJPEGImage(nWidth, nHeight, pDIB, NULL, 4, 0, IF_WIC, false, 0, 1, 0);
		}
	} catch (...) {
		// fatal error in WIC
	}
}

void CImageLoadThread::ProcessReadDDSRequest(CRequest* request) {
	try {
		int nWidth = 0, nHeight = 0;
		// DDSWrapper returns a new[] BGRA buffer whose ownership transfers to CJPEGImage (~CJPEGImage delete[]).
		void* pPixelData = DDSWrapper::ReadImage(nWidth, nHeight, request->OutOfMemory, request->FileName);
		if (pPixelData != NULL) {
			std::unique_ptr<uint8[]> pOrigAlpha;
			COLORREF bgColor = CSettingsProvider::This().ColorTransparency();
			// Capture straight alpha before compositing onto background color (NULL when fully opaque).
			pOrigAlpha.reset(ExtractAlphaChannel((const uint32*)pPixelData, nWidth, nHeight));
			AlphaBlendBackgroundParallel((uint32*)pPixelData, nWidth * nHeight);
			request->Image = new CJPEGImage(nWidth, nHeight, pPixelData, NULL, 4, 0, IF_DDS, false, 0, 1, 0);
			if (pOrigAlpha) {
				request->Image->SetOriginalAlpha(pOrigAlpha.release(), bgColor);
			}
		}
	} catch (...) {
		delete request->Image;
		request->Image = NULL;
		request->ExceptionError = true;
	}
}

bool CImageLoadThread::ProcessImageAfterLoad(CRequest * request) {
	// set process parameters depending on filename
	request->Image->SetFileDependentProcessParams(request->FileName, &(request->ProcessParams));

	// First do rotation, this maybe modifies the width and height
	if (!request->Image->VerifyRotation(CRotationParams(request->ProcessParams.RotationParams, request->ProcessParams.RotationParams.Rotation + request->ProcessParams.UserRotation))) {
		return false;
	}

	// Do nothing (except rotation) if processing after load turned off
	if (GetProcessingFlag(request->ProcessParams.ProcFlags, PFLAG_NoProcessingAfterLoad)) {
		return true;
	}

	int nWidth = request->Image->OrigWidth();
	int nHeight = request->Image->OrigHeight();

	double dZoom = request->ProcessParams.Zoom;
	CSize newSize;
	if (dZoom < 0.0) {
		newSize = Helpers::GetImageRect(nWidth, nHeight, 
			request->ProcessParams.TargetWidth, request->ProcessParams.TargetHeight, request->ProcessParams.AutoZoomMode, dZoom);
	} else {
		newSize = CSize((int)(nWidth*dZoom + 0.5), (int)(nHeight*dZoom + 0.5));
	}

	newSize.cx = max(1, min(65535, newSize.cx));
	newSize.cy = max(1, min(65535, newSize.cy)); // max size must not be bigger than this after zoom

	// clip to target rectangle
	CSize clippedSize(min(request->ProcessParams.TargetWidth, newSize.cx), 
		min(request->ProcessParams.TargetHeight, newSize.cy));

	LimitOffsets(request->ProcessParams.Offsets, CSize(request->ProcessParams.TargetWidth, request->ProcessParams.TargetHeight), newSize);

	// this will process the image and cache the processed DIB in the CJPEGImage instance
	CPoint offsetInImage = request->Image->ConvertOffset(newSize, clippedSize, request->ProcessParams.Offsets);
	return NULL != request->Image->GetDIB(newSize, clippedSize, offsetInImage,
		request->ProcessParams.ImageProcParams, request->ProcessParams.ProcFlags);
}
