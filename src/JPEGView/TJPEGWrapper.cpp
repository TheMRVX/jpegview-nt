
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

// Standard IJG luminance quantization table (quality 50, natural 8x8 order)
static const int c_stdLumQuant[64] = {
	16, 11, 10, 16, 24, 40, 51, 61,
	12, 12, 14, 19, 26, 58, 60, 55,
	14, 13, 16, 24, 40, 57, 69, 56,
	14, 17, 22, 29, 51, 87, 80, 62,
	18, 22, 37, 56, 68, 109, 103, 77,
	24, 35, 55, 64, 81, 104, 113, 92,
	49, 64, 78, 87, 103, 121, 120, 101,
	72, 92, 95, 98, 112, 100, 103, 99
};

// Standard JPEG zigzag scan order (ITU-T T.81 Fig. A.6): maps zigzag index -> natural 8x8 index
static const int c_zigzagOrder[64] = {
	 0,  1,  8, 16,  9,  2,  3, 10,
	17, 24, 32, 25, 18, 11,  4,  5,
	12, 19, 26, 33, 40, 48, 41, 34,
	27, 20, 13,  6,  7, 14, 21, 28,
	35, 42, 49, 56, 57, 50, 43, 36,
	29, 22, 15, 23, 30, 37, 44, 51,
	58, 59, 52, 45, 38, 31, 39, 46,
	53, 60, 61, 54, 47, 55, 62, 63
};

// Reverse of IJG jpeg_quality_scaling: derive quality 1..100 from a natural-order luminance quant table.
static int QualityFromQuantTable(const int quant[64]) {
	int bestQuality = -1;
	double bestError = 1e30;
	for (int q = 1; q <= 100; q++) {
		int scale = (q < 50) ? (5000 / q) : (200 - 2 * q);
		double error = 0.0;
		for (int i = 0; i < 64; i++) {
			int expected = (c_stdLumQuant[i] * scale + 50) / 100;
			if (expected < 1) expected = 1;
			if (expected > 255) expected = 255;
			double diff = (double)(quant[i] - expected);
			error += diff * diff;
		}
		if (error < bestError) {
			bestError = error;
			bestQuality = q;
		}
	}
	return bestQuality;
}

int TurboJpeg::EstimateQuality(const void *buffer, int sizebytes) {
	const unsigned char* pStream = (const unsigned char*)buffer;
	// Bounds invariant: require valid SOI header and guard every marker/length/DQT read against sizebytes.
	if (pStream == NULL || sizebytes < 4 || pStream[0] != 0xFF || pStream[1] != 0xD8) {
		return -1;
	}

	int nIndex = 2;
	while (nIndex + 4 <= sizebytes) {
		if (pStream[nIndex] != 0xFF) {
			break; // entropy-coded data reached before DQT
		}
		unsigned char marker = pStream[nIndex + 1];
		if (marker == 0xFF) { // fill byte
			nIndex++;
			continue;
		}
		if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
			nIndex += 2;
			continue;
		}
		if (marker == 0xDA || marker == 0xD9) {
			break; // SOS / EOI
		}
		int nSegLen = (pStream[nIndex + 2] << 8) | pStream[nIndex + 3];
		if (nSegLen < 2 || nSegLen > sizebytes - (nIndex + 2)) {
			break;
		}
		if (marker == 0xDB) { // DQT: may contain multiple quantization tables
			int nPos = nIndex + 4;
			int nEnd = nIndex + 2 + nSegLen;
			while (nPos < nEnd) {
				int nPqTq = pStream[nPos++];
				int nPrecision = nPqTq >> 4;
				int nTableId = nPqTq & 0x0F;
				int nTableBytes = (nPrecision == 0) ? 64 : ((nPrecision == 1) ? 128 : -1);
				if (nTableBytes < 0 || nTableBytes > nEnd - nPos) {
					break;
				}
				if (nTableId == 0 && nPrecision == 0) {
					int quant[64];
					for (int i = 0; i < 64; i++) {
						quant[c_zigzagOrder[i]] = pStream[nPos + i];
					}
					return QualityFromQuantTable(quant);
				}
				nPos += nTableBytes;
			}
		}
		nIndex += 2 + nSegLen;
	}
	return -1;
}

void * TurboJpeg::Compress(const void *source,
					  int width,
					  int height,
					  int &len,
					  bool &outOfMemory,
					  int quality,
					  int densityUnits,
					  int xDensity,
					  int yDensity,
					  TJSAMP chromoSamp)
{
	outOfMemory = false;
	len = 0;
	if (quality < 1) quality = 1;
	if (quality > 100) quality = 100;
	// Only standard lossy subsampling modes apply to 24 bpp BGR input.
	if (chromoSamp != TJSAMP_444 && chromoSamp != TJSAMP_422 &&
		chromoSamp != TJSAMP_420 && chromoSamp != TJSAMP_440) {
		chromoSamp = TJSAMP_420;
	}
	tjhandle hEncoder = tj3Init(TJINIT_COMPRESS);
	if (hEncoder == NULL) {
		return NULL;
	}

	unsigned char* pJPEGCompressed = NULL;
	size_t nCompressedLen = 0;
	tj3Set(hEncoder, TJPARAM_SUBSAMP, chromoSamp);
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
