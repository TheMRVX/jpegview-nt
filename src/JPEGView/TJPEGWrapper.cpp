
#include "stdafx.h"
#include "TJPEGWrapper.h"
#include "libjpeg-turbo\include\turbojpeg.h"
#include "MaxImageDef.h"
#include "ICCProfileTransform.h"
#include "SettingsProvider.h"
#include <limits.h>

void * TurboJpeg::ReadImage(int &width,
					   int &height,
					   int &nchannels,
					   TJSAMP &chromoSubsampling,
					   bool &outOfMemory,
					   const void *buffer,
					   int sizebytes,
					   int *pDensityUnits,
					   int *pXDensity,
					   int *pYDensity)
{
	outOfMemory = false;
	width = height = 0;
	nchannels = 3;
	chromoSubsampling = TJSAMP_420;
	if (pDensityUnits != NULL) *pDensityUnits = 0;
	if (pXDensity != NULL) *pXDensity = 0;
	if (pYDensity != NULL) *pYDensity = 0;

	tjhandle hDecoder = tj3Init(TJINIT_DECOMPRESS);
	if (hDecoder == NULL) {
		return NULL;
	}

	// Retain APP2/extra markers so tj3GetICCProfile() can extract embedded ICC profiles.
	tj3Set(hDecoder, TJPARAM_SAVEMARKERS, 2);

	unsigned char* pPixelData = NULL;
	int nResult = tj3DecompressHeader(hDecoder, (unsigned char*)buffer, sizebytes);
	if (nResult == 0) {
		width = tj3Get(hDecoder, TJPARAM_JPEGWIDTH);
		height = tj3Get(hDecoder, TJPARAM_JPEGHEIGHT);
		chromoSubsampling = (TJSAMP)tj3Get(hDecoder, TJPARAM_SUBSAMP);
		if (pDensityUnits != NULL) *pDensityUnits = tj3Get(hDecoder, TJPARAM_DENSITYUNITS);
		if (pXDensity != NULL) *pXDensity = tj3Get(hDecoder, TJPARAM_XDENSITY);
		if (pYDensity != NULL) *pYDensity = tj3Get(hDecoder, TJPARAM_YDENSITY);
		// Preserve 500M px ceiling on x64 per ADR-0002 to prevent 32-bit stride*height wraparound
		if (abs((double)width * height) > MAX_IMAGE_PIXELS) {
			outOfMemory = true;
		} else if (width <= MAX_IMAGE_DIMENSION && height <= MAX_IMAGE_DIMENSION && chromoSubsampling != TJSAMP_UNKNOWN) {
			// Ownership invariant: pPixelData is allocated with new[] (TJPAD(width*3)*height) and freed by caller with delete[].
			int nStride = TJPAD(width * 3);
			pPixelData = new(std::nothrow) unsigned char[(size_t)nStride * (size_t)height];
			if (pPixelData != NULL) {
				nResult = tj3Decompress8(hDecoder, (unsigned char*)buffer, sizebytes, pPixelData, nStride, TJPF_BGR);
				if (nResult != 0) {
					delete[] pPixelData;
					pPixelData = NULL;
				} else if (CSettingsProvider::This().UseEmbeddedColorProfiles()) {
					// Ownership invariant: iccBuf returned by tj3GetICCProfile() must be released with tj3Free().
					unsigned char* pIccBuf = NULL;
					size_t nIccSize = 0;
					if (tj3GetICCProfile(hDecoder, &pIccBuf, &nIccSize) != 0) {
						pIccBuf = NULL;
						nIccSize = 0;
					}
					unsigned int iccLen = (pIccBuf != NULL && nIccSize > 0 && nIccSize <= UINT_MAX) ? (unsigned int)nIccSize : 0;
					void* pTransform = ICCProfileTransform::CreateTransform(iccLen ? pIccBuf : NULL, iccLen, ICCProfileTransform::FORMAT_BGR);
					if (pTransform != NULL) {
						ICCProfileTransform::DoTransform(pTransform, pPixelData, pPixelData, width, height, nStride);
						ICCProfileTransform::DeleteTransform(pTransform);
					}
					if (pIccBuf != NULL) {
						tj3Free(pIccBuf);
					}
				}
			} else {
				outOfMemory = true;
			}
		}
	}

	tj3Destroy(hDecoder);

	return pPixelData;
}

void * TurboJpeg::Compress(const void *source,
					  int width,
					  int height,
					  int &len,
					  bool &outOfMemory,
					  int quality,
					  int densityUnits,
					  int xDensity,
					  int yDensity)
{
	outOfMemory = false;
	len = 0;
	tjhandle hEncoder = tj3Init(TJINIT_COMPRESS);
	if (hEncoder == NULL) {
		return NULL;
	}

	unsigned char* pJPEGCompressed = NULL;
	size_t nCompressedLen = 0;
	tj3Set(hEncoder, TJPARAM_SUBSAMP, TJSAMP_420);
	tj3Set(hEncoder, TJPARAM_QUALITY, quality);
	if (densityUnits >= 0 && densityUnits <= 2 && xDensity > 0 && yDensity > 0) {
		tj3Set(hEncoder, TJPARAM_DENSITYUNITS, densityUnits);
		tj3Set(hEncoder, TJPARAM_XDENSITY, xDensity);
		tj3Set(hEncoder, TJPARAM_YDENSITY, yDensity);
	}
	int nResult = tj3Compress8(hEncoder, (unsigned char*)source, width, TJPAD(width * 3), height, TJPF_BGR,
		&pJPEGCompressed, &nCompressedLen);
	if (nResult != 0 || nCompressedLen > INT_MAX) {
		if (pJPEGCompressed == NULL) {
			outOfMemory = true;
		}
		Free(pJPEGCompressed);
		pJPEGCompressed = NULL;
	}

	len = (int)nCompressedLen;

	tj3Destroy(hEncoder);

	return pJPEGCompressed;
}

void TurboJpeg::Free(void* buffer) {
	tj3Free(buffer);
}
