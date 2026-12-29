#include "StdAfx.h"
#include "SaveImage.h"
#include "JPEGImage.h"
#include "BasicProcessing.h"
#include "Helpers.h"
#include "SettingsProvider.h"
#include "ParameterDB.h"
#include "EXIFReader.h"
#include "TJPEGWrapper.h"
#include "WEBPWrapper.h"
#include "JXLWrapper.h"
#include "QOIWrapper.h"
#include "MaxImageDef.h"
#include <gdiplus.h>
#include <vector>

//////////////////////////////////////////////////////////////////////////////////////////////
// Helpers
//////////////////////////////////////////////////////////////////////////////////////////////

// Removes an existing comment segment (if any) and returns the new JPEG stream, NULL if no comment was found in stream
static uint8* RemoveExistingCommentSegment(void* pJPEGStream, int& nStreamLength) {
	uint8* pCommentSeg = (uint8*)Helpers::FindJPEGMarker(pJPEGStream, nStreamLength, 0xFE);
	if (pCommentSeg != NULL) {
		int nLenSegment = pCommentSeg[2] * 256 + pCommentSeg[3];
		int nHeader = (int)(pCommentSeg - (uint8*)pJPEGStream);
		uint8* pNewBuffer = new uint8[nStreamLength - nLenSegment];
		memcpy(pNewBuffer, pJPEGStream, nHeader);
		memcpy(&(pNewBuffer[nHeader]), pCommentSeg + nLenSegment, nStreamLength - nHeader - nLenSegment);
		nStreamLength = nStreamLength - nLenSegment;
		return pNewBuffer;
	}
	return NULL;
}

// Finds first JPEG marker, returns NULL if none found (invalid JPEG stream?)
static uint8* FindFirstJPEGMarker(void* pJPEGStream, int nStreamLength) {
	uint8* pStream = (uint8*)pJPEGStream;
	if (pStream == NULL || nStreamLength < 3 || pStream[0] != 0xFF || pStream[1] != 0xD8) {
		return NULL; // not a JPEG
	}
	int nIndex = 2;
	do {
		if (pStream[nIndex] == 0xFF) {
			// block header found, skip padding bytes
			while (pStream[nIndex] == 0xFF && nIndex < nStreamLength) nIndex++;
			break;
		}
		else {
			break; // block with pixel data found, start hashing from here
		}
	} while (nIndex < nStreamLength);

	if (pStream[nIndex] != 0) {
		return &(pStream[nIndex - 1]); // place on marker start
	}
	else {
		return NULL;
	}
}

// Inserts the specified string as a JPEG comment into the JPEG stream. Returns NULL in case of errors, a new JPEG stream otherwise
// The string is written as UTF-8
static uint8* InsertCommentBlock(void* pJPEGStream, int& nStreamLength, LPCTSTR comment) {
	const int MAX_COMMENT_LEN = 4096;
	uint8* pFirstJPGMarker = FindFirstJPEGMarker(pJPEGStream, nStreamLength);
	if (pFirstJPGMarker == NULL) {
		return NULL;
	}

	int numberOfCharsToConvert = min(MAX_COMMENT_LEN, (int)_tcslen(comment));
	int utf8Length = ::WideCharToMultiByte(CP_UTF8, 0, comment, numberOfCharsToConvert, NULL, 0, NULL, NULL);
	if (utf8Length == 0) {
		return NULL;
	}

	char* pBuffer = new char[utf8Length];
	::WideCharToMultiByte(CP_UTF8, 0, comment, numberOfCharsToConvert, pBuffer, utf8Length, 0, 0);

	uint8* pNewStream = new uint8[nStreamLength + utf8Length + 4]; // +4: two bytes marker, two bytes segment length
	
	if (pFirstJPGMarker[1] == 0xE0) {
		int nApp0Len = pFirstJPGMarker[2] * 256 + pFirstJPGMarker[3];
		pFirstJPGMarker += 2;
		pFirstJPGMarker += nApp0Len;
	}

	int nSizeToMarker = (int)(pFirstJPGMarker - (uint8*)pJPEGStream);
	memcpy(pNewStream, pJPEGStream, nSizeToMarker);

	// Comment segment marker
	pNewStream[nSizeToMarker] = 0xFF;
	pNewStream[nSizeToMarker + 1] = 0xFE;

	// Segment length
	int nCommentSegLen = 2 + utf8Length;
	pNewStream[nSizeToMarker + 2] = nCommentSegLen >> 8;
	pNewStream[nSizeToMarker + 3] = nCommentSegLen & 0xFF;

	// Comment and the rest of the JPEG stream
	memcpy(&(pNewStream[nSizeToMarker + 4]), pBuffer, utf8Length);
	memcpy(&(pNewStream[nSizeToMarker + 2 + nCommentSegLen]), &(((uint8*)pJPEGStream)[nSizeToMarker]), nStreamLength - nSizeToMarker);

	nStreamLength += nCommentSegLen + 2;

	delete[] pBuffer;

	return pNewStream;
}

// Gets the thumbnail as a 24 bpp BGR DIB, returns size of thumbnail in sizeThumb
static void* GetThumbnailDIB(CJPEGImage * pImage, CSize& sizeThumb) {
	EProcessingFlags eFlags = pImage->GetLastProcessFlags();
	eFlags = (EProcessingFlags)(eFlags | PFLAG_HighQualityResampling);
	eFlags = (EProcessingFlags)(eFlags & ~PFLAG_AutoContrastSection);
	eFlags = (EProcessingFlags)(eFlags & ~PFLAG_KeepParams);
	CImageProcessingParams params = pImage->GetLastProcessParams();
	params.Sharpen = 0.0;
	double dZoom;
	sizeThumb = Helpers::GetImageRect(pImage->OrigWidth(), pImage->OrigHeight(), 160, 160, Helpers::ZM_FitToScreenNoZoom, dZoom);
	void* pDIB32bpp = pImage->GetThumbnailDIB(sizeThumb, params, eFlags);
	if (pDIB32bpp == NULL) {
		return NULL;
	}
	uint32 nSizeLinePadded = Helpers::DoPadding(sizeThumb.cx*3, 4);
	uint32 nSizeBytes = nSizeLinePadded*sizeThumb.cy;
	char* pDIB24bpp = new char[nSizeBytes];
	CBasicProcessing::Convert32bppTo24bppDIB(sizeThumb.cx, sizeThumb.cy, pDIB24bpp, pDIB32bpp, false);
	return pDIB24bpp;
}

static int GetJFIFBlockLength(unsigned char* pJPEGStream, int nStreamLength) {
	if (pJPEGStream != NULL && nStreamLength >= 6 && pJPEGStream[2] == 0xFF && pJPEGStream[3] == 0xE0) {
		int nJFIFLength = pJPEGStream[4] * 256 + pJPEGStream[5] + 2;
		if (nJFIFLength >= 4 && 2 + nJFIFLength <= nStreamLength) {
			return nJFIFLength;
		}
	}
	return 0;
}

// Reconstructs straight 32bpp BGRA pixels by un-blending colorTransparency using the preserved alpha plane.
// Ownership: caller must free the returned buffer with delete[].
static uint32* BuildStraightBGRA32(const uint32* pBlended32, const uint8* pAlpha, int nWidth, int nHeight, COLORREF bgColor) {
	if (pBlended32 == NULL || pAlpha == NULL || nWidth <= 0 || nHeight <= 0) {
		return NULL;
	}
	size_t nTotal = (size_t)nWidth * (size_t)nHeight;
	uint32* pOut = new(std::nothrow) uint32[nTotal];
	if (pOut == NULL) {
		return NULL;
	}
	const int bgR = (int)GetRValue(bgColor);
	const int bgG = (int)GetGValue(bgColor);
	const int bgB = (int)GetBValue(bgColor);
	for (size_t i = 0; i < nTotal; i++) {
		uint8 a = pAlpha[i];
		if (a == 0) {
			pOut[i] = 0;
		} else if (a == 255) {
			pOut[i] = (pBlended32[i] & 0x00FFFFFFu) | 0xFF000000u;
		} else {
			uint32 px = pBlended32[i];
			int cr = (int)((px >> 16) & 0xFF);
			int cg = (int)((px >> 8) & 0xFF);
			int cb = (int)(px & 0xFF);
			int invA = 255 - (int)a;
			int r = (cr * 255 - bgR * invA + ((int)a / 2)) / (int)a;
			int g = (cg * 255 - bgG * invA + ((int)a / 2)) / (int)a;
			int b = (cb * 255 - bgB * invA + ((int)a / 2)) / (int)a;
			r = max(0, min(255, r));
			g = max(0, min(255, g));
			b = max(0, min(255, b));
			pOut[i] = ((uint32)a << 24) | ((uint32)r << 16) | ((uint32)g << 8) | (uint32)b;
		}
	}
	return pOut;
}

// Returns the compressed JPEG stream that must be freed by the caller. NULL in case of error.
static void* CompressAndSave(LPCTSTR sFileName, CJPEGImage * pImage, 
							 void* pData, int nWidth, int nHeight, int nQuality, int& nJPEGStreamLen, 
							 bool& tjFreeNeeded, bool bCopyEXIF, bool bDeleteThumbnail) {
	nJPEGStreamLen = 0;
	tjFreeNeeded = true;
	bool bOutOfMemory;
	int nDensityUnits = pImage->GetDensityUnits();
	int nXDensity = pImage->GetXDensity();
	int nYDensity = pImage->GetYDensity();
	unsigned char* pTargetStream = (unsigned char*) TurboJpeg::Compress(pData, nWidth, nHeight, 
		nJPEGStreamLen, bOutOfMemory, nQuality, nDensityUnits, nXDensity, nYDensity,
		pImage->GetJPEGChromoSampling());
	if (pTargetStream == NULL) {
		return NULL;
	}

	FILE *fptr = _tfopen(sFileName, _T("wb"));
	if (fptr == NULL) {
		TurboJpeg::Free(pTargetStream);
		return NULL;
	}

	// If EXIF data is present, insert APP1 EXIF while keeping JFIF APP0 when valid DPI/DPCM density is present
	if (pImage->GetEXIFData() != NULL && bCopyEXIF) {
		const int cnAdditionalThumbBytes = 32000;
		int nEXIFBlockLenCorrection = 0;
		int nJFIFLength = GetJFIFBlockLength(pTargetStream, nJPEGStreamLen);
		int nKeepJFIFLen = ((nDensityUnits == 1 || nDensityUnits == 2) && nJFIFLength > 0) ? nJFIFLength : 0;
		size_t nAllocSize = (size_t)nJPEGStreamLen + (size_t)pImage->GetEXIFDataLength() + cnAdditionalThumbBytes + (size_t)nKeepJFIFLen;
		unsigned char* pNewStream = new(std::nothrow) unsigned char[nAllocSize];
		if (pNewStream != NULL) {
			memcpy(pNewStream, pTargetStream, 2 + (size_t)nKeepJFIFLen); // copy SOI (+ JFIF APP0 when preserving DPI)
			memcpy(pNewStream + 2 + nKeepJFIFLen, pImage->GetEXIFData(), pImage->GetEXIFDataLength()); // copy EXIF block

			// Set image orientation back to normal orientation, we save the pixels as displayed
			CEXIFReader exifReader(pNewStream + 2 + nKeepJFIFLen, IF_JPEG);
			exifReader.WriteImageOrientation(1); // 1 means default orientation (unrotated)
			if (bDeleteThumbnail) {
				exifReader.DeleteThumbnail();
			} else if (exifReader.HasJPEGCompressedThumbnail()) {
				// recreate EXIF thumbnail image
				CSize sizeThumb;
				void* pDIBThumb = GetThumbnailDIB(pImage, sizeThumb);
				if (pDIBThumb != NULL) {
					int nJPEGThumbStreamLen = 0;
					unsigned char* pJPEGThumb = (unsigned char*) TurboJpeg::Compress(pDIBThumb, sizeThumb.cx, sizeThumb.cy, nJPEGThumbStreamLen, bOutOfMemory, 70);
					if (pJPEGThumb != NULL) {
						int nThumbJFIFLen = GetJFIFBlockLength(pJPEGThumb, nJPEGThumbStreamLen);
						nEXIFBlockLenCorrection = nJPEGThumbStreamLen - nThumbJFIFLen - exifReader.GetJPEGThumbStreamLen();
						if (nEXIFBlockLenCorrection <= cnAdditionalThumbBytes && pImage->GetEXIFDataLength() + nEXIFBlockLenCorrection < 65536) {
							exifReader.UpdateJPEGThumbnail(pJPEGThumb + 2 + nThumbJFIFLen, nJPEGThumbStreamLen - 2 - nThumbJFIFLen, nEXIFBlockLenCorrection, sizeThumb);
						} else {
							nEXIFBlockLenCorrection = 0;
						}
						// Ownership fix: TurboJpeg::Compress allocates via libjpeg-turbo (tj3Free), not C++ new[]
						TurboJpeg::Free(pJPEGThumb);
					}
					delete[] pDIBThumb;
				}
			}

			int nTailOffset = 2 + nJFIFLength;
			int nTailLen = nJPEGStreamLen - nTailOffset;
			memcpy(pNewStream + 2 + nKeepJFIFLen + pImage->GetEXIFDataLength() + nEXIFBlockLenCorrection, pTargetStream + nTailOffset, nTailLen);
			TurboJpeg::Free(pTargetStream);
			pTargetStream = pNewStream;
			tjFreeNeeded = false;
			nJPEGStreamLen = nJPEGStreamLen - nJFIFLength + nKeepJFIFLen + pImage->GetEXIFDataLength() + nEXIFBlockLenCorrection;
		}
	}

	// Take over existing JPEG comment from the old image
	LPCTSTR sComment = pImage->GetJPEGComment();
	if (sComment != NULL && sComment[0] != 0) {
		uint8* pNewStream = RemoveExistingCommentSegment(pTargetStream, nJPEGStreamLen);
		if (pNewStream != NULL) {
			if (tjFreeNeeded) TurboJpeg::Free(pTargetStream); else delete[] pTargetStream;
			pTargetStream = pNewStream;
			tjFreeNeeded = false;
		}
		pNewStream = InsertCommentBlock(pTargetStream, nJPEGStreamLen, sComment);
		if (pNewStream != NULL) {
			if (tjFreeNeeded) TurboJpeg::Free(pTargetStream); else delete[] pTargetStream;
			pTargetStream = pNewStream;
			tjFreeNeeded = false;
		}
	}

	bool bSuccess = fwrite(pTargetStream, 1, nJPEGStreamLen, fptr) == nJPEGStreamLen;
	fclose(fptr);

	// delete partial file if no success
	if (!bSuccess) {
		if (tjFreeNeeded) TurboJpeg::Free(pTargetStream); else delete[] pTargetStream;
		_tunlink(sFileName);
		return NULL;
	}

	// Success, return compressed JPEG stream
	return pTargetStream;
}

// pData must point to 24 bit BGR DIB (or 32 bit BGRA when bHasAlpha is true)
static bool SaveWebP(LPCTSTR sFileName, void* pData, int nWidth, int nHeight, bool bUseLosslessWEBP, bool bHasAlpha) {
	FILE *fptr = _tfopen(sFileName, _T("wb"));
	if (fptr == NULL) {
		return false;
	}

	bool bSuccess = false;
	try {
		uint8* pOutput;
		size_t nSize;
		int nQuality = CSettingsProvider::This().WEBPSaveQuality();
		pOutput = (uint8*)WebpReaderWriter::Compress((uint8*)pData, nWidth, nHeight, nSize, nQuality, bUseLosslessWEBP, bHasAlpha);
		if (pOutput != NULL && nSize > 0) {
			bSuccess = fwrite(pOutput, 1, nSize, fptr) == nSize;
		}
		fclose(fptr);
		WebpReaderWriter::FreeMemory(pOutput);
	} catch(...) {
		fclose(fptr);
	}

	// delete partial file if no success
	if (!bSuccess) {
		_tunlink(sFileName);
		return false;
	}

	return true;
}

// pData must point to 24 bit BGR DIB (or 32 bit straight BGRA when bHasAlpha is true)
static bool SaveJXL(LPCTSTR sFileName, void* pData, int nWidth, int nHeight, bool bUseLosslessJXL, bool bHasAlpha) {
	uint8* pOutput = NULL;
	size_t nSize = 0;
	try {
		int nQuality = CSettingsProvider::This().JXLSaveQuality();
		pOutput = (uint8*)JxlReader::Compress((uint8*)pData, nWidth, nHeight, nSize, nQuality, bUseLosslessJXL, bHasAlpha);
	} catch (...) {
		JxlReader::Free(pOutput);
		return false;
	}

	if (pOutput == NULL || nSize == 0) {
		JxlReader::Free(pOutput);
		return false;
	}

	// Open the destination file only after encoding succeeds so failures never truncate it.
	FILE* fptr = _tfopen(sFileName, _T("wb"));
	if (fptr == NULL) {
		JxlReader::Free(pOutput);
		return false;
	}

	bool bSuccess = fwrite(pOutput, 1, nSize, fptr) == nSize;
	fclose(fptr);
	JxlReader::Free(pOutput);

	// delete partial file if no success
	if (!bSuccess) {
		_tunlink(sFileName);
		return false;
	}

	return true;
}

// pData must point to 24 bit BGR DIB (or 32 bit BGRA when bHasAlpha is true)
static bool SaveQOI(LPCTSTR sFileName, void* pData, int nWidth, int nHeight, bool bHasAlpha) {
	FILE* fptr = _tfopen(sFileName, _T("wb"));
	if (fptr == NULL) {
		return false;
	}

	bool bSuccess = false;
	try {
		uint8* pOutput;
		int nSize;
		pOutput = (uint8*)QoiReaderWriter::Compress((uint8*)pData, nWidth, nHeight, nSize, bHasAlpha);
		if (pOutput != NULL && nSize > 0) {
			bSuccess = fwrite(pOutput, 1, nSize, fptr) == nSize;
		}
		fclose(fptr);
		QoiReaderWriter::FreeMemory(pOutput);
	}
	catch (...) {
		fclose(fptr);
	}

	// delete partial file if no success
	if (!bSuccess) {
		_tunlink(sFileName);
		return false;
	}

	return true;
}

// Copied from MS sample
static int GetEncoderClsid(const WCHAR* format, CLSID* pClsid) {
   UINT  num = 0;          // number of image encoders
   UINT  size = 0;         // size of the image encoder array in bytes

   Gdiplus::GetImageEncodersSize(&num, &size);
   if(size == 0)
	  return -1;  // Failure

   Gdiplus::ImageCodecInfo* pImageCodecInfo = (Gdiplus::ImageCodecInfo*)(malloc(size));

   Gdiplus::GetImageEncoders(num, size, pImageCodecInfo);

   for(UINT j = 0; j < num; ++j) {
	  if( wcscmp(pImageCodecInfo[j].MimeType, format) == 0 ) {
		 *pClsid = pImageCodecInfo[j].Clsid;
		 free(pImageCodecInfo);
		 return j;  // Success
	  }    
   }

   free(pImageCodecInfo);
   return -1;  // Failure
}

// Saves the given 24 bpp BGR (or 32 bpp straight BGRA when bHasAlpha is true) DIB data using GDI+
static bool SaveGDIPlus(LPCTSTR sFileName, EImageFormat eFileFormat, void* pData, int nWidth, int nHeight, bool bHasAlpha, float fDpiX, float fDpiY) {
	int nStride = bHasAlpha ? (nWidth * 4) : Helpers::DoPadding(nWidth * 3, 4);
	Gdiplus::PixelFormat fmt = bHasAlpha ? PixelFormat32bppARGB : PixelFormat24bppRGB;
	Gdiplus::Bitmap* pBitmap = new Gdiplus::Bitmap(nWidth, nHeight, nStride, fmt, (BYTE*)pData);
	if (pBitmap->GetLastStatus() != Gdiplus::Ok) {
		delete pBitmap;
		return false;
	}
	if (fDpiX > 0.5f && fDpiY > 0.5f) {
		pBitmap->SetResolution(fDpiX, fDpiY);
	}

	const wchar_t* sMIMEType = NULL;
	switch (eFileFormat) {
		case IF_WindowsBMP:
			sMIMEType = L"image/bmp";
			break;
		case IF_PNG:
			sMIMEType = L"image/png";
			break;
		case IF_TIFF:
			sMIMEType = L"image/tiff";
			break;
	}

	CLSID encoderClsid;
	int result = (sMIMEType == NULL) ? -1 : GetEncoderClsid(sMIMEType, &encoderClsid);
	if (result < 0) {
		delete pBitmap;
		return false;
	}

	const wchar_t* sFileNameUnicode;
	sFileNameUnicode = (const wchar_t*)sFileName;

	bool bOk = pBitmap->Save(sFileNameUnicode, &encoderClsid, NULL) == Gdiplus::Ok;

	delete pBitmap;
	return bOk;
}

//////////////////////////////////////////////////////////////////////////////////////////////
// CSaveImage
//////////////////////////////////////////////////////////////////////////////////////////////

bool CSaveImage::SaveImage(LPCTSTR sFileName, CJPEGImage * pImage, const CImageProcessingParams& procParams,
			 EProcessingFlags eFlags, bool bFullSize, bool bUseLosslessWEBP, bool bCreateParameterDBEntry) {
	pImage->EnableDimming(false);

	CSize imageSize;
	void* pDIB32bpp;

	if (bFullSize) {
		imageSize = pImage->OrigSize();
		pDIB32bpp = pImage->GetDIB(imageSize, imageSize, CPoint(0, 0), procParams, eFlags);
	} else {
		imageSize = CSize(pImage->DIBWidth(), pImage->DIBHeight());
		pDIB32bpp = pImage->DIBPixelsLastProcessed(true);
	}

	if (pDIB32bpp == NULL) {
		pImage->EnableDimming(true);
		return false;
	}

	EImageFormat eFileFormat = Helpers::GetImageFormat(sFileName);
	float fDpiX = 0.0f, fDpiY = 0.0f;
	if (pImage->GetDensityUnits() == 1 && pImage->GetXDensity() > 0 && pImage->GetYDensity() > 0) {
		fDpiX = (float)pImage->GetXDensity();
		fDpiY = (float)pImage->GetYDensity();
	} else if (pImage->GetDensityUnits() == 2 && pImage->GetXDensity() > 0 && pImage->GetYDensity() > 0) {
		fDpiX = (float)pImage->GetXDensity() * 2.54f;
		fDpiY = (float)pImage->GetYDensity() * 2.54f;
	}

	bool bPreserveAlpha = bFullSize && pImage->GetOriginalAlpha() != NULL &&
		(eFileFormat == IF_PNG || eFileFormat == IF_TIFF || eFileFormat == IF_WEBP || eFileFormat == IF_QOI || eFileFormat == IF_JXL);
	uint32* pBGRA32 = bPreserveAlpha ?
		BuildStraightBGRA32((const uint32*)pDIB32bpp, pImage->GetOriginalAlpha(), imageSize.cx, imageSize.cy, pImage->GetTransparencyColor()) :
		NULL;
	bool bHasAlphaData = (pBGRA32 != NULL);

	char* pDIB24bpp = NULL;
	if (!bHasAlphaData) {
		size_t nSizeLinePadded = (size_t)Helpers::DoPadding(imageSize.cx * 3, 4);
		size_t nSizeBytes = nSizeLinePadded * (size_t)imageSize.cy;
		pDIB24bpp = new(std::nothrow) char[nSizeBytes];
		if (pDIB24bpp == NULL) {
			pImage->EnableDimming(true);
			return false;
		}
		CBasicProcessing::Convert32bppTo24bppDIB(imageSize.cx, imageSize.cy, pDIB24bpp, pDIB32bpp, false);
	}

	bool bSuccess = false;
	__int64 nPixelHash = 0;
	if (eFileFormat == IF_JPEG || eFileFormat == IF_JPEG_Embedded) {
		// Save JPEG not over GDI+ - we want to keep the meta-data if there is meta-data
		// Prefer the original JPEG quality when known so saving does not inflate or degrade the file (JPEGSaveQuality=0).
		int nConfiguredQuality = CSettingsProvider::This().JPEGSaveQuality();
		int nQuality = nConfiguredQuality;
		if (nConfiguredQuality == 0) {
			nQuality = pImage->GetJPEGQuality();
			if (nQuality < 1 || nQuality > 100) {
				nQuality = 85;
			}
		}
		int nJPEGStreamLen;
		bool tjFreeNeeded;
		void* pCompressedJPEG = CompressAndSave(sFileName, pImage, pDIB24bpp, imageSize.cx, imageSize.cy, 
			nQuality, nJPEGStreamLen, tjFreeNeeded, true, !bFullSize);
		bSuccess = pCompressedJPEG != NULL;
		if (bSuccess) {
			nPixelHash = Helpers::CalculateJPEGFileHash(pCompressedJPEG, nJPEGStreamLen);
			if (tjFreeNeeded) {
				TurboJpeg::Free((unsigned char*)pCompressedJPEG);
			} else {
				delete[] pCompressedJPEG;
			}
		}
	} else {
		void* pSaveData = bHasAlphaData ? (void*)pBGRA32 : (void*)pDIB24bpp;
		if (eFileFormat == IF_WEBP) {
			bSuccess = SaveWebP(sFileName, pSaveData, imageSize.cx, imageSize.cy, bUseLosslessWEBP, bHasAlphaData);
		} else if (eFileFormat == IF_JXL) {
			bSuccess = SaveJXL(sFileName, pSaveData, imageSize.cx, imageSize.cy, bUseLosslessWEBP, bHasAlphaData);
		} else if (eFileFormat == IF_QOI) {
			bSuccess = SaveQOI(sFileName, pSaveData, imageSize.cx, imageSize.cy, bHasAlphaData);
		} else {
			bSuccess = SaveGDIPlus(sFileName, eFileFormat, pSaveData, imageSize.cx, imageSize.cy, bHasAlphaData, fDpiX, fDpiY);
		}
		if (bSuccess) {
			CJPEGImage tempImage(imageSize.cx, imageSize.cy, pDIB32bpp, NULL, 4, 0, IF_Unknown, false, 0, 1, 0);
			nPixelHash = tempImage.GetUncompressedPixelHash();
			tempImage.DetachOriginalPixels();
		}
	}

	delete[] pBGRA32;
	delete[] pDIB24bpp;
	pDIB24bpp = NULL;

	// Create database entry to avoid processing image again
	if (bSuccess && bCreateParameterDBEntry && CSettingsProvider::This().CreateParamDBEntryOnSave()) {
		if (nPixelHash != 0) {
			CParameterDBEntry newEntry;
			CImageProcessingParams ippNone(0.0, 1.0, 1.0, CSettingsProvider::This().Sharpen(), 0.0, 0.5, 0.5, 0.25, 0.5, 0.0, 0.0, 0.0);
			EProcessingFlags procFlagsNone = GetProcessingFlag(eFlags, PFLAG_HighQualityResampling) ? PFLAG_HighQualityResampling : PFLAG_None;
			newEntry.InitFromProcessParams(ippNone, procFlagsNone, CRotationParams(0));
			newEntry.SetHash(nPixelHash);
			CParameterDB::This().AddEntry(newEntry);
		}
	}
	pImage->EnableDimming(true);

	return bSuccess;
}

bool CSaveImage::SaveImage(LPCTSTR sFileName, CJPEGImage * pImage, bool bUseLosslessWEBP)
{
	CImageProcessingParams paramsNotUsed;
	return SaveImage(sFileName, pImage, paramsNotUsed, PFLAG_None, false, bUseLosslessWEBP, false);
}

bool CSaveImage::ConvertToJXL(LPCTSTR sJxlFile, LPCTSTR sJpegFile) {
	if (sJxlFile == NULL || sJpegFile == NULL || _tcsicmp(sJxlFile, sJpegFile) == 0) {
		return false;
	}

	HANDLE hFile = ::CreateFile(sJpegFile, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return false;
	}

	uint8* pOutput = NULL;
	size_t nSize = 0;
	try {
		// Query size from the open handle (avoids TOCTOU) and enforce MAX_JPEG_FILE_SIZE.
		__int64 nFileSize64 = Helpers::GetFileSize(hFile);
		if (nFileSize64 <= 0 || nFileSize64 > (__int64)MAX_JPEG_FILE_SIZE) {
			::CloseHandle(hFile);
			return false;
		}

		const size_t nFileSize = (size_t)nFileSize64;
		std::vector<uint8_t> jpegData(nFileSize);
		size_t totalRead = 0;
		const DWORD maxChunk = 0x10000000u; // 256 MiB chunk avoids DWORD truncation on large reads
		while (totalRead < nFileSize) {
			size_t remaining = nFileSize - totalRead;
			DWORD toRead = (remaining > (size_t)maxChunk) ? maxChunk : (DWORD)remaining;
			DWORD bytesRead = 0;
			if (!::ReadFile(hFile, jpegData.data() + totalRead, toRead, &bytesRead, NULL) || bytesRead == 0) {
				::CloseHandle(hFile);
				return false;
			}
			totalRead += (size_t)bytesRead;
		}
		::CloseHandle(hFile);
		hFile = INVALID_HANDLE_VALUE;

		pOutput = (uint8*)JxlReader::CompressJPEG(jpegData.data(), jpegData.size(), nSize);
		jpegData.clear();
		jpegData.shrink_to_fit();
	} catch (...) {
		if (hFile != INVALID_HANDLE_VALUE) {
			::CloseHandle(hFile);
		}
		JxlReader::Free(pOutput);
		return false;
	}

	if (pOutput == NULL || nSize == 0) {
		JxlReader::Free(pOutput);
		return false;
	}

	// Open the destination file only after transcoding succeeds so failures never truncate it.
	FILE* fptr = _tfopen(sJxlFile, _T("wb"));
	if (fptr == NULL) {
		JxlReader::Free(pOutput);
		return false;
	}

	bool bSuccess = fwrite(pOutput, 1, nSize, fptr) == nSize;
	fclose(fptr);
	JxlReader::Free(pOutput);

	// delete partial file if no success
	if (!bSuccess) {
		_tunlink(sJxlFile);
		return false;
	}

	return true;
}
