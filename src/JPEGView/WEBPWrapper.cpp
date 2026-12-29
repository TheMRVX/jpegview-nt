#include "stdafx.h"

#include "WEBPWrapper.h"
#include "webp/decode.h"
#include "webp/encode.h"
#include "webp/demux.h"
#include "MaxImageDef.h"
#include "Helpers.h"
#include "ICCProfileTransform.h"
#include <new>
#include <string>
#include <vector>

struct WebpReaderWriter::webp_cache {
	WebPAnimDecoder* decoder = NULL;
	WebPData data = { NULL, 0 };
	std::vector<uint8_t> raw_data;
	std::wstring fileName;
	int prev_frame_timestamp = 0;
	int current_frame_index = -1;
	int width = 0;
	int height = 0;
	void* transform = NULL;
};

WebpReaderWriter::webp_cache WebpReaderWriter::cache;

// WebP decoder static cache lock (RAII pattern prevents deadlocks on error/exception paths)
class CWebpLock {
public:
	CWebpLock() { ::InitializeCriticalSection(&m_cs); }
	~CWebpLock() { ::DeleteCriticalSection(&m_cs); }
	CRITICAL_SECTION m_cs;
};

class CScopedWebpLock {
public:
	explicit CScopedWebpLock(CWebpLock& lock) : m_cs(lock.m_cs) { ::EnterCriticalSection(&m_cs); }
	~CScopedWebpLock() { ::LeaveCriticalSection(&m_cs); }
	CScopedWebpLock(const CScopedWebpLock&) = delete;
	CScopedWebpLock& operator=(const CScopedWebpLock&) = delete;
private:
	CRITICAL_SECTION& m_cs;
};

static CWebpLock s_webpLock;

static bool MatchesCachedWebpFile(const wchar_t* fileName, const std::wstring& cachedFileName) {
	return fileName != NULL && !cachedFileName.empty() && _wcsicmp(cachedFileName.c_str(), fileName) == 0;
}

// Caller must hold s_webpLock.
void* WebpReaderWriter::DecodeCachedFrameLocked(int targetFrameIndex,
	int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	bool& outOfMemory)
{
	WebPAnimDecoder* decoder = cache.decoder;
	width = cache.width;
	height = cache.height;
	nchannels = 4;
	has_animation = true;
	outOfMemory = false;

	if (decoder == NULL) {
		return NULL;
	}

	WebPAnimInfo anim_info;
	WebPAnimDecoderGetInfo(decoder, &anim_info);
	frame_count = max((int)anim_info.frame_count, 1);

	int desiredFrame = (targetFrameIndex >= 0) ? (targetFrameIndex % frame_count) : 0;
	if (desiredFrame <= cache.current_frame_index || !WebPAnimDecoderHasMoreFrames(decoder)) {
		if (desiredFrame <= cache.current_frame_index) {
			WebPAnimDecoderReset(decoder);
			cache.prev_frame_timestamp = 0;
			cache.current_frame_index = -1;
		} else if (!WebPAnimDecoderHasMoreFrames(decoder)) {
			WebPAnimDecoderReset(decoder);
			cache.prev_frame_timestamp = 0;
			cache.current_frame_index = -1;
		}
	}

	// Decode frames until reaching desiredFrame (or at least one frame when current_frame_index == -1).
	int timestamp = cache.prev_frame_timestamp;
	uint8_t* buf = NULL;
	do {
		if (!WebPAnimDecoderHasMoreFrames(decoder)) {
			WebPAnimDecoderReset(decoder);
			cache.prev_frame_timestamp = 0;
			cache.current_frame_index = -1;
		}
		if (!WebPAnimDecoderGetNext(decoder, &buf, &timestamp)) {
			return NULL;
		}
		cache.current_frame_index++;
		timestamp = max(timestamp, 0);
		if (timestamp < cache.prev_frame_timestamp) {
			cache.prev_frame_timestamp = 0;
		}
		frame_time = timestamp - cache.prev_frame_timestamp;
		cache.prev_frame_timestamp = timestamp;
	} while (cache.current_frame_index < desiredFrame);

	size_t totalBytes = (size_t)width * (size_t)height * (size_t)nchannels;
	uint8_t* pPixelData = new(std::nothrow) unsigned char[totalBytes];
	if (pPixelData == NULL) {
		outOfMemory = true;
		return NULL;
	}

	// Try copying with ICCP transform
	if (!ICCProfileTransform::DoTransform(cache.transform, buf, pPixelData, width, height)) {
		// Copy frame to output buffer directly otherwise
		memcpy(pPixelData, buf, totalBytes);
	}

	return pPixelData;
}

void* WebpReaderWriter::ReadCachedImage(const wchar_t* fileName,
	int targetFrameIndex,
	int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory)
{
	CScopedWebpLock lock(s_webpLock);
	exif_chunk = NULL;
	outOfMemory = false;
	if (!cache.decoder || cache.raw_data.empty() || !MatchesCachedWebpFile(fileName, cache.fileName)) {
		return NULL;
	}
	return DecodeCachedFrameLocked(targetFrameIndex, width, height, nchannels, has_animation, frame_count, frame_time, outOfMemory);
}

void* WebpReaderWriter::ReadImage(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const wchar_t* fileName,
	int targetFrameIndex,
	const void* buffer,
	int sizebytes)
{
	CScopedWebpLock lock(s_webpLock);

	uint8* pPixelData = NULL;
	WebPBitstreamFeatures features;
	width = height = 0;
	nchannels = 4;
	has_animation = false;
	frame_count = 1;
	frame_time = 0;
	outOfMemory = false;
	exif_chunk = NULL;

	if (!cache.decoder || cache.raw_data.empty() || !MatchesCachedWebpFile(fileName, cache.fileName)) {
		DeleteCacheInternal();
		if (buffer == NULL || sizebytes <= 0) {
			return NULL;
		}
		if (!WebPGetInfo((const uint8_t*)buffer, sizebytes, &width, &height)) {
			return NULL;
		}
		if (width <= 0 || height <= 0 || width > MAX_IMAGE_DIMENSION || height > MAX_IMAGE_DIMENSION) {
			return NULL;
		}
		if (WebPGetFeatures((const uint8_t*)buffer, sizebytes, &features) != VP8_STATUS_OK) {
			return NULL;
		}
		if ((double)width * (double)height > MAX_IMAGE_PIXELS) {
			outOfMemory = true;
			return NULL;
		}

		// Check for ICCP and EXIF chunks
		WebPData data;
		data.bytes = (const uint8_t*)buffer;
		data.size = sizebytes;
		WebPDemuxer* demuxer = WebPDemux(&data);
		void* transform = NULL;
		if (demuxer != NULL) {
			WebPChunkIterator chunk_iter;
			const void* pIcc = NULL;
			unsigned int nIcc = 0;
			if (WebPDemuxGetChunk(demuxer, "ICCP", 1, &chunk_iter)) {
				pIcc = chunk_iter.chunk.bytes;
				nIcc = (unsigned int)chunk_iter.chunk.size;
			}
			transform = ICCProfileTransform::CreateTransform(pIcc, nIcc, ICCProfileTransform::FORMAT_BGRA);
			WebPDemuxReleaseChunkIterator(&chunk_iter);

			if (WebPDemuxGetChunk(demuxer, "EXIF", 1, &chunk_iter)) {
				WebPData exif = chunk_iter.chunk;
				if (exif.size > 8 && exif.size < 65528 && exif.bytes != NULL) {
					exif_chunk = malloc(exif.size + 10);
					if (exif_chunk != NULL) {
						memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
						*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(exif.size + 8);
						memcpy((uint8_t*)exif_chunk + 10, exif.bytes, exif.size);
					}
				}
			}
			WebPDemuxReleaseChunkIterator(&chunk_iter);
			WebPDemuxDelete(demuxer);
		} else {
			transform = ICCProfileTransform::CreateTransform(NULL, 0, ICCProfileTransform::FORMAT_BGRA);
		}

		has_animation = features.has_animation != 0;
		if (!has_animation) {
			int nStride = width * nchannels;
			size_t size = (size_t)height * (size_t)nStride;
			pPixelData = new(std::nothrow) unsigned char[size];
			if (pPixelData == NULL) {
				ICCProfileTransform::DeleteTransform(transform);
				outOfMemory = true;
				return NULL;
			}
			WebPDecodeBGRAInto((const uint8_t*)buffer, sizebytes, pPixelData, size, nStride);

			// ICCP transform in place
			ICCProfileTransform::DoTransform(transform, pPixelData, pPixelData, width, height);
			ICCProfileTransform::DeleteTransform(transform);

			return pPixelData;
		}

		// Cache WebP data in std::vector (owned by cache; never pass to WebPDataClear).
		try {
			cache.raw_data.assign((const uint8_t*)buffer, (const uint8_t*)buffer + sizebytes);
		} catch (const std::bad_alloc&) {
			ICCProfileTransform::DeleteTransform(transform);
			outOfMemory = true;
			return NULL;
		}
		WebPAnimDecoderOptions anim_config;
		WebPAnimDecoderOptionsInit(&anim_config);
		anim_config.color_mode = MODE_BGRA;
		cache.data.bytes = cache.raw_data.data();
		cache.data.size = cache.raw_data.size();
		cache.decoder = WebPAnimDecoderNew(&cache.data, &anim_config);
		if (cache.decoder == NULL) {
			ICCProfileTransform::DeleteTransform(transform);
			DeleteCacheInternal();
			return NULL;
		}
		cache.fileName = (fileName != NULL) ? fileName : L"";
		cache.prev_frame_timestamp = 0;
		cache.current_frame_index = -1;
		cache.width = width;
		cache.height = height;
		cache.transform = transform;
	}

	return DecodeCachedFrameLocked(targetFrameIndex, width, height, nchannels, has_animation, frame_count, frame_time, outOfMemory);
}

void WebpReaderWriter::DeleteCacheInternal() {
	if (cache.decoder != NULL) {
		WebPAnimDecoderDelete(cache.decoder);
	}
	ICCProfileTransform::DeleteTransform(cache.transform);
	cache.decoder = NULL;
	cache.data = { NULL, 0 };
	cache.raw_data.clear();
	cache.fileName.clear();
	cache.prev_frame_timestamp = 0;
	cache.current_frame_index = -1;
	cache.width = 0;
	cache.height = 0;
	cache.transform = NULL;
}

void WebpReaderWriter::DeleteCache() {
	CScopedWebpLock lock(s_webpLock);
	DeleteCacheInternal();
}

void WebpReaderWriter::DeleteCacheIfFile(const wchar_t* fileName) {
	CScopedWebpLock lock(s_webpLock);
	if (MatchesCachedWebpFile(fileName, cache.fileName)) {
		DeleteCacheInternal();
	}
}

void* WebpReaderWriter::Compress(const void* source,
	int width,
	int height,
	size_t& len,
	int quality,
	bool lossless,
	bool hasAlpha) {

	uint8* pOutput = NULL;
	if (hasAlpha) {
		if (lossless)
			len = WebPEncodeLosslessBGRA((const uint8*)source, width, height, width * 4, &pOutput);
		else
			len = WebPEncodeBGRA((const uint8*)source, width, height, width * 4, (float)quality, &pOutput);
	} else {
		if (lossless)
			len = WebPEncodeLosslessBGR((uint8*)source, width, height, Helpers::DoPadding(width * 3, 4), &pOutput);
		else
			len = WebPEncodeBGR((uint8*)source, width, height, Helpers::DoPadding(width * 3, 4), (float)quality, &pOutput);
	}
	return pOutput;
}

void WebpReaderWriter::FreeMemory(void* pointer) {
	free(pointer);
}
