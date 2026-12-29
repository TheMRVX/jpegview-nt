#include "stdafx.h"

#include "AVIFWrapper.h"
#include "avif/avif.h"
#include "BasicProcessing.h"
#include "MaxImageDef.h"
#include "ICCProfileTransform.h"
#include "SettingsProvider.h"
#include <new>
#include <string>

struct AvifReader::avif_cache {
	avifDecoder* decoder = NULL;
	avifRGBImage rgb = { 0 };
	uint8_t* data = NULL;
	size_t data_size = 0;
	void* transform = NULL;
	bool transform_checked = false;
	std::wstring fileName;
};

AvifReader::avif_cache AvifReader::cache;

// AVIF decoder static cache lock (RAII pattern prevents deadlocks on error/exception paths)
class CAvifLock {
public:
	CAvifLock() { ::InitializeCriticalSection(&m_cs); }
	~CAvifLock() { ::DeleteCriticalSection(&m_cs); }
	CRITICAL_SECTION m_cs;
};

class CScopedAvifLock {
public:
	explicit CScopedAvifLock(CAvifLock& lock) : m_cs(lock.m_cs) { ::EnterCriticalSection(&m_cs); }
	~CScopedAvifLock() { ::LeaveCriticalSection(&m_cs); }
	CScopedAvifLock(const CScopedAvifLock&) = delete;
	CScopedAvifLock& operator=(const CScopedAvifLock&) = delete;
private:
	CRITICAL_SECTION& m_cs;
};

static CAvifLock s_avifLock;

static bool MatchesCachedAvifFile(const wchar_t* fileName, const std::wstring& cachedFileName) {
	return fileName != NULL && !cachedFileName.empty() && _wcsicmp(cachedFileName.c_str(), fileName) == 0;
}

// Caller must hold s_avifLock.
void* AvifReader::DecodeLocked(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int frame_index,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const void* buffer,
	int sizebytes)
{
	outOfMemory = false;
	width = height = 0;
	nchannels = 4;
	has_animation = false;
	frame_count = 1;
	frame_time = 0;
	exif_chunk = NULL;

	avifResult result;
	int nthreads = CSettingsProvider::This().NumberOfCoresToUse(); // use configured core count from INI

	// Cache animations
	if (cache.decoder == NULL) {
		if (buffer == NULL || sizebytes <= 0) {
			DeleteCacheInternal();
			return NULL;
		}
		cache.data = (uint8_t*)malloc(sizebytes);
		if (cache.data == NULL) {
			DeleteCacheInternal();
			outOfMemory = true;
			return NULL;
		}
		memcpy(cache.data, buffer, sizebytes);
		cache.decoder = avifDecoderCreate();
		if (cache.decoder == NULL) {
			DeleteCacheInternal();
			outOfMemory = true;
			return NULL;
		}
		cache.decoder->maxThreads = nthreads;
		cache.decoder->strictFlags = AVIF_STRICT_DISABLED;
		result = avifDecoderSetIOMemory(cache.decoder, cache.data, sizebytes);
		if (result != AVIF_RESULT_OK) {
			DeleteCacheInternal();
			return NULL;
		}
		result = avifDecoderParse(cache.decoder);
		if (result != AVIF_RESULT_OK) {
			DeleteCacheInternal();
			return NULL;
		}
		cache.rgb = { 0 };
		cache.data_size = sizebytes;
		cache.transform_checked = false;
	}

	// Decode a frame
	result = avifDecoderNthImage(cache.decoder, frame_index);
	if (result != AVIF_RESULT_OK) {
		DeleteCacheInternal();
		return NULL;
	}
	avifRGBImageSetDefaults(&cache.rgb, cache.decoder->image);
	cache.rgb.depth = 8;
	cache.rgb.format = AVIF_RGB_FORMAT_BGRA;
	cache.rgb.maxThreads = nthreads;

	width = cache.rgb.width;
	height = cache.rgb.height;
	has_animation = cache.decoder->imageCount > 1;
	frame_count = cache.decoder->imageCount;
	frame_time = (int)(cache.decoder->imageTiming.duration * 1000.0);

	// Bounds invariant: enforce ADR-0002 dimension and 500M px caps before allocating pixel buffer.
	if (width <= 0 || height <= 0 || width > MAX_IMAGE_DIMENSION || height > MAX_IMAGE_DIMENSION) {
		DeleteCacheInternal();
		return NULL;
	}
	if ((double)width * (double)height > MAX_IMAGE_PIXELS) {
		outOfMemory = true;
		DeleteCacheInternal();
		return NULL;
	}

	size_t size = (size_t)width * (size_t)nchannels * (size_t)height;
	cache.rgb.pixels = new(std::nothrow) unsigned char[size];
	if (cache.rgb.pixels == NULL) {
		outOfMemory = true;
		if (!has_animation) DeleteCacheInternal();
		return NULL;
	}
	cache.rgb.rowBytes = width * nchannels;
	result = avifImageYUVToRGB(cache.decoder->image, &cache.rgb);
	if (result != AVIF_RESULT_OK) {
		delete[] cache.rgb.pixels;
		cache.rgb.pixels = NULL;
		DeleteCacheInternal();
		return NULL;
	}

	// Handle clap, irot and imir boxes
	avifTransformFlags flags = cache.decoder->image->transformFlags;
	if (flags & AVIF_TRANSFORM_CLAP) {
		avifCleanApertureBox* clap = &cache.decoder->image->clap;
		avifCropRect crop;
		avifDiagnostics diag;
		if (avifCropRectConvertCleanApertureBox(&crop, clap, width, height, cache.decoder->image->yuvFormat, &diag)) {
			POINT point = { crop.x, crop.y };
			SIZE sz = { crop.width, crop.height };
			void* pixels = CBasicProcessing::Crop32bpp(width, height, cache.rgb.pixels, CRect(point, sz));
			if (pixels != NULL) {
				delete[] cache.rgb.pixels;
				cache.rgb.pixels = (uint8_t*)pixels;
				width = crop.width;
				height = crop.height;
			}
		}
	}
	if (flags & AVIF_TRANSFORM_IROT) {
		int angle = 360 - cache.decoder->image->irot.angle * 90;
		void* pixels = CBasicProcessing::Rotate32bpp(width, height, cache.rgb.pixels, angle);
		if (pixels != NULL) {
			delete[] cache.rgb.pixels;
			cache.rgb.pixels = (uint8_t*)pixels;
			if (angle != 180) {
				int temp = width;
				width = height;
				height = temp;
			}
		}
	}
	if (flags & AVIF_TRANSFORM_IMIR) {
		void* pixels = CBasicProcessing::Mirror32bpp(width, height, cache.rgb.pixels, cache.decoder->image->imir.axis);
		if (pixels != NULL) {
			delete[] cache.rgb.pixels;
			cache.rgb.pixels = (uint8_t*)pixels;
		}
	}

	avifRWData icc = cache.decoder->image->icc;
	if (!cache.transform_checked) {
		cache.transform = ICCProfileTransform::CreateTransform(
			(icc.data != NULL && icc.size > 0) ? icc.data : NULL,
			(icc.data != NULL && icc.size > 0) ? (unsigned int)icc.size : 0,
			ICCProfileTransform::FORMAT_BGRA);
		cache.transform_checked = true;
	}
	ICCProfileTransform::DoTransform(cache.transform, cache.rgb.pixels, cache.rgb.pixels, width, height);

	avifRWData exif = cache.decoder->image->exif;
	if (exif.size > 8 && exif.size < 65528 && exif.data != NULL) {
		exif_chunk = malloc(exif.size + 10);
		if (exif_chunk != NULL) {
			memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
			*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(exif.size + 8);
			memcpy((uint8_t*)exif_chunk + 10, exif.data, exif.size);
		}
	}

	void* pPixelData = cache.rgb.pixels;
	cache.rgb.pixels = NULL;
	if (!has_animation)
		DeleteCacheInternal();

	return pPixelData;
}

void* AvifReader::ReadCachedImage(const wchar_t* fileName,
	int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int frame_index,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory)
{
	CScopedAvifLock lock(s_avifLock);
	exif_chunk = NULL;
	outOfMemory = false;
	if (cache.decoder == NULL || !MatchesCachedAvifFile(fileName, cache.fileName)) {
		return NULL;
	}
	return DecodeLocked(width, height, nchannels, has_animation, frame_index, frame_count, frame_time,
		exif_chunk, outOfMemory, NULL, 0);
}

void* AvifReader::ReadImage(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int frame_index,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const wchar_t* fileName,
	const void* buffer,
	int sizebytes)
{
	CScopedAvifLock lock(s_avifLock);
	if (cache.decoder != NULL && !MatchesCachedAvifFile(fileName, cache.fileName)) {
		DeleteCacheInternal();
	}
	if (cache.decoder == NULL) {
		cache.fileName = (fileName != NULL) ? fileName : L"";
	}
	return DecodeLocked(width, height, nchannels, has_animation, frame_index, frame_count, frame_time,
		exif_chunk, outOfMemory, buffer, sizebytes);
}

void AvifReader::DeleteCacheInternal() {
	if (cache.decoder)
		avifDecoderDestroy(cache.decoder);
	free(cache.data);
	ICCProfileTransform::DeleteTransform(cache.transform);
	cache = avif_cache{};
}

void AvifReader::DeleteCache() {
	CScopedAvifLock lock(s_avifLock);
	DeleteCacheInternal();
}

void AvifReader::DeleteCacheIfFile(const wchar_t* fileName) {
	CScopedAvifLock lock(s_avifLock);
	if (MatchesCachedAvifFile(fileName, cache.fileName)) {
		DeleteCacheInternal();
	}
}
