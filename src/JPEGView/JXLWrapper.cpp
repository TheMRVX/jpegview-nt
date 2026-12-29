#include "stdafx.h"

#include "JXLWrapper.h"
#include "jxl/decode.h"
#include "jxl/decode_cxx.h"
#include "jxl/resizable_parallel_runner.h"
#include "jxl/resizable_parallel_runner_cxx.h"
#include "MaxImageDef.h"
#include "ICCProfileTransform.h"
#include "SettingsProvider.h"
#include <new>
#include <string>

struct JxlReader::jxl_cache {
	JxlDecoderPtr decoder;
	JxlResizableParallelRunnerPtr runner;
	JxlBasicInfo info = {};
	std::vector<uint8_t> file_data;
	std::wstring fileName;
	int prev_frame_timestamp = 0;
	int width = 0;
	int height = 0;
	void* transform = NULL;
	bool transform_checked = false;
	bool use_uint16 = false;
	std::vector<uint8_t> exif;
};

JxlReader::jxl_cache JxlReader::cache;

// JXL decoder static cache lock (RAII pattern prevents deadlocks on exceptions/early returns)
class CJxlLock {
public:
	CJxlLock() { ::InitializeCriticalSection(&m_cs); }
	~CJxlLock() { ::DeleteCriticalSection(&m_cs); }
	CRITICAL_SECTION m_cs;
};

class CScopedJxlLock {
public:
	explicit CScopedJxlLock(CJxlLock& lock) : m_cs(lock.m_cs) { ::EnterCriticalSection(&m_cs); }
	~CScopedJxlLock() { ::LeaveCriticalSection(&m_cs); }
	CScopedJxlLock(const CScopedJxlLock&) = delete;
	CScopedJxlLock& operator=(const CScopedJxlLock&) = delete;
private:
	CRITICAL_SECTION& m_cs;
};

static CJxlLock s_jxlLock;

static bool MatchesCachedJxlFile(const wchar_t* fileName, const std::wstring& cachedFileName) {
	return fileName != NULL && !cachedFileName.empty() && _wcsicmp(cachedFileName.c_str(), fileName) == 0;
}

static JxlColorEncoding MakePreferredSRGBEncoding(uint32_t numColorChannels) {
	JxlColorEncoding srgb = {};
	srgb.color_space = (numColorChannels == 1) ? JXL_COLOR_SPACE_GRAY : JXL_COLOR_SPACE_RGB;
	srgb.white_point = JXL_WHITE_POINT_D65;
	srgb.primaries = JXL_PRIMARIES_SRGB;
	srgb.transfer_function = JXL_TRANSFER_FUNCTION_SRGB;
	srgb.rendering_intent = JXL_RENDERING_INTENT_RELATIVE;
	return srgb;
}

// based on https://github.com/libjxl/libjxl/blob/main/examples/decode_oneshot.cc
// and https://github.com/libjxl/libjxl/blob/main/examples/decode_exif_metadata.cc
bool JxlReader::DecodeJpegXlOneShot(const uint8_t* jxl, size_t size, std::vector<uint8_t>* pixels, int& xsize,
	int& ysize, bool& have_animation, int& frame_count, int& frame_time, std::vector<uint8_t>* icc_profile,
	bool& use_uint16, bool& outOfMemory) {

	if (cache.decoder.get() == NULL) {
		if (jxl == NULL || size == 0) {
			return false;
		}
		try {
			cache.file_data.assign(jxl, jxl + size);
		} catch (const std::bad_alloc&) {
			outOfMemory = true;
			return false;
		}

		cache.runner = JxlResizableParallelRunnerMake(nullptr);
		cache.decoder = JxlDecoderMake(nullptr);
		if (!cache.runner || !cache.decoder) {
			outOfMemory = true;
			return false;
		}

		if (JXL_DEC_SUCCESS !=
			JxlDecoderSubscribeEvents(cache.decoder.get(), JXL_DEC_BASIC_INFO |
				JXL_DEC_COLOR_ENCODING |
				JXL_DEC_BOX |
				JXL_DEC_FRAME |
				JXL_DEC_FULL_IMAGE)) {
			return false;
		}

		if (JXL_DEC_SUCCESS != JxlDecoderSetDecompressBoxes(cache.decoder.get(), JXL_TRUE)) {
			return false;
		}

		// Ensure straight alpha matching ExtractAlphaChannel / AlphaBlendBackgroundParallel.
		(void)JxlDecoderSetUnpremultiplyAlpha(cache.decoder.get(), JXL_TRUE);

		if (JXL_DEC_SUCCESS != JxlDecoderSetParallelRunner(cache.decoder.get(),
			JxlResizableParallelRunner,
			cache.runner.get())) {
			return false;
		}

		cache.use_uint16 = CSettingsProvider::This().UseEmbeddedColorProfiles();
		cache.transform_checked = false;
		JxlDecoderSetInput(cache.decoder.get(), cache.file_data.data(), cache.file_data.size());
		JxlDecoderCloseInput(cache.decoder.get());
	}

	use_uint16 = cache.use_uint16;
	JxlBasicInfo info;
	JxlPixelFormat format = { 4, use_uint16 ? JXL_TYPE_UINT16 : JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0 };
	const constexpr size_t kChunkSize = 65536;
	size_t output_pos = 0;

	bool loop_check = false;
	for (;;) {
		JxlDecoderStatus status = JxlDecoderProcessInput(cache.decoder.get());

		if (status == JXL_DEC_ERROR) {
			return false;
		} else if (status == JXL_DEC_NEED_MORE_INPUT) {
			return false;
		} else if (status == JXL_DEC_BASIC_INFO) {
			if (JXL_DEC_SUCCESS != JxlDecoderGetBasicInfo(cache.decoder.get(), &info)) {
				return false;
			}
			cache.info = info;
			if (cache.info.xsize == 0 || cache.info.ysize == 0 ||
				cache.info.xsize > MAX_IMAGE_DIMENSION || cache.info.ysize > MAX_IMAGE_DIMENSION)
				return false;
			if ((double)cache.info.xsize * (double)cache.info.ysize > MAX_IMAGE_PIXELS) {
				outOfMemory = true;
				return false;
			}
			JxlResizableParallelRunnerSetThreads(
				cache.runner.get(),
				JxlResizableParallelRunnerSuggestThreads(info.xsize, info.ysize));
		} else if (status == JXL_DEC_COLOR_ENCODING) {
			JxlColorEncoding srgb = MakePreferredSRGBEncoding(cache.info.num_color_channels);
			if (!use_uint16) {
				// Ask libjxl to convert XYB directly to sRGB gamma when color management is off.
				(void)JxlDecoderSetPreferredColorProfile(cache.decoder.get(), &srgb);
				icc_profile->clear();
			} else {
				// Get the ICC color profile of the pixel data; gracefully fall back to sRGB if absent.
				size_t icc_size = 0;
				if (JXL_DEC_SUCCESS ==
					JxlDecoderGetICCProfileSize(
						cache.decoder.get(), JXL_COLOR_PROFILE_TARGET_DATA, &icc_size) && icc_size > 0) {
					try {
						icc_profile->resize(icc_size);
					} catch (const std::bad_alloc&) {
						outOfMemory = true;
						return false;
					}
					if (JXL_DEC_SUCCESS != JxlDecoderGetColorAsICCProfile(
						cache.decoder.get(),
						JXL_COLOR_PROFILE_TARGET_DATA,
						icc_profile->data(), icc_profile->size())) {
						icc_profile->clear();
						(void)JxlDecoderSetPreferredColorProfile(cache.decoder.get(), &srgb);
					}
				} else {
					icc_profile->clear();
					(void)JxlDecoderSetPreferredColorProfile(cache.decoder.get(), &srgb);
				}
			}
		} else if (status == JXL_DEC_FRAME) {
			JxlFrameHeader header;
			JxlDecoderGetFrameHeader(cache.decoder.get(), &header);
			JxlAnimationHeader animation = cache.info.animation;
			if (animation.tps_numerator)
				frame_time = (int)(1000.0 * header.duration * animation.tps_denominator / animation.tps_numerator);
			else
				frame_time = 0;
		} else if (status == JXL_DEC_NEED_IMAGE_OUT_BUFFER) {
			size_t buffer_size;
			if (JXL_DEC_SUCCESS !=
				JxlDecoderImageOutBufferSize(cache.decoder.get(), &format, &buffer_size)) {
				return false;
			}
			// Bounds invariant: JXL_DEC_BASIC_INFO enforces xsize/ysize <= MAX_IMAGE_DIMENSION
			// and xsize * ysize <= MAX_IMAGE_PIXELS (500M px on x64); widen to size_t before multiplying.
			size_t bytes_per_pixel = use_uint16 ? 8 : 4;
			size_t expected_size = (size_t)cache.info.xsize * (size_t)cache.info.ysize * bytes_per_pixel;
			if (buffer_size != expected_size) {
				return false;
			}
			try {
				pixels->resize(expected_size);
			} catch (const std::bad_alloc&) {
				outOfMemory = true;
				return false;
			}
			void* pixels_buffer = (void*)pixels->data();
			size_t pixels_buffer_size = pixels->size() * sizeof(uint8_t);
			if (JXL_DEC_SUCCESS != JxlDecoderSetImageOutBuffer(cache.decoder.get(), &format,
				pixels_buffer,
				pixels_buffer_size)) {
				return false;
			}
		} else if (status == JXL_DEC_FULL_IMAGE) {
			// Full frame has been decoded
			xsize = cache.info.xsize;
			ysize = cache.info.ysize;
			have_animation = cache.info.have_animation;
			if (have_animation) {
				// TODO: Find a better way to indicate unknown frame count. JPEG XL images do not store number of frames.
				frame_count = 2;
			} else {
				frame_count = 1;
			}
			return true;
		} else if (status == JXL_DEC_SUCCESS) {
			// All decoding successfully finished, we are at the end of the file.
			// We must rewind the decoder to get a new frame.
			if (loop_check)
				return false; // escape infinite loop
			loop_check = true;
			JxlDecoderRewind(cache.decoder.get());
			JxlDecoderSubscribeEvents(cache.decoder.get(), JXL_DEC_FRAME | JXL_DEC_FULL_IMAGE);
			JxlDecoderSetInput(cache.decoder.get(), cache.file_data.data(), cache.file_data.size());
			JxlDecoderCloseInput(cache.decoder.get());
		} else if (status == JXL_DEC_BOX) {
			if (!cache.exif.empty()) {
				size_t remaining = JxlDecoderReleaseBoxBuffer(cache.decoder.get());
				cache.exif.resize(cache.exif.size() - remaining);
			} else {
				JxlBoxType type;
				if (JXL_DEC_SUCCESS !=
					JxlDecoderGetBoxType(cache.decoder.get(), type, true)) {
					return false;
				}
				if (!memcmp(type, "Exif", 4)) {
					cache.exif.resize(kChunkSize);
					JxlDecoderSetBoxBuffer(cache.decoder.get(), cache.exif.data(), cache.exif.size());
				}
			}
		} else if (status == JXL_DEC_BOX_NEED_MORE_OUTPUT) {
			size_t remaining = JxlDecoderReleaseBoxBuffer(cache.decoder.get());
			output_pos += kChunkSize - remaining;
			cache.exif.resize(cache.exif.size() + kChunkSize);
			JxlDecoderSetBoxBuffer(cache.decoder.get(), cache.exif.data() + output_pos, cache.exif.size() - output_pos);
		} else {
			return false;
		}
	}
}

// Caller must hold s_jxlLock.
void* JxlReader::DecodeLocked(const wchar_t* fileName,
	int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const void* buffer,
	int sizebytes)
{
	(void)fileName;
	outOfMemory = false;
	width = height = 0;
	nchannels = 4;
	has_animation = false;
	frame_count = 1;
	frame_time = 0;
	unsigned char* pPixelData = NULL;
	exif_chunk = NULL;

	std::vector<uint8_t> pixels;
	std::vector<uint8_t> icc_profile;
	bool use_uint16 = false;
	if (!DecodeJpegXlOneShot((const uint8_t*)buffer, (size_t)(sizebytes > 0 ? sizebytes : 0), &pixels, width, height,
		has_animation, frame_count, frame_time, &icc_profile, use_uint16, outOfMemory)) {
		DeleteCacheInternal();
		return NULL;
	}

	size_t numPixels = (size_t)width * (size_t)height;
	size_t size = numPixels * (size_t)nchannels;
	pPixelData = new(std::nothrow) unsigned char[size];
	if (pPixelData == NULL) {
		outOfMemory = true;
		DeleteCacheInternal();
		return NULL;
	}

	if (!cache.transform_checked) {
		const void* pIcc = icc_profile.empty() ? NULL : icc_profile.data();
		unsigned int nIcc = (unsigned int)icc_profile.size();
		cache.transform = ICCProfileTransform::CreateTransform(pIcc, nIcc,
			use_uint16 ? ICCProfileTransform::FORMAT_RGBA_16 : ICCProfileTransform::FORMAT_RGBA);
		cache.transform_checked = true;
	}

	if (!ICCProfileTransform::DoTransform(cache.transform, pixels.data(), pPixelData, width, height)) {
		if (use_uint16) {
			// Fallback 16-bit RGBA -> 8-bit BGRA with exact rounding (no overflow).
			const uint16_t* src16 = (const uint16_t*)pixels.data();
			for (size_t i = 0; i < numPixels; i++) {
				size_t idx = i * 4;
				pPixelData[idx + 0] = (uint8_t)(((uint32_t)src16[idx + 2] * 255u + 32768u) / 65535u);
				pPixelData[idx + 1] = (uint8_t)(((uint32_t)src16[idx + 1] * 255u + 32768u) / 65535u);
				pPixelData[idx + 2] = (uint8_t)(((uint32_t)src16[idx + 0] * 255u + 32768u) / 65535u);
				pPixelData[idx + 3] = (uint8_t)(((uint32_t)src16[idx + 3] * 255u + 32768u) / 65535u);
			}
		} else {
			// RGBA -> BGRA conversion (with little-endian integers)
			uint32_t* data = (uint32_t*)pixels.data();
			for (size_t i = 0; i < numPixels; i++) {
				((uint32_t*)pPixelData)[i] = _rotr(_byteswap_ulong(data[i]), 8);
			}
		}
	}

	// Copy Exif data into the format understood by CEXIFReader
	if (!cache.exif.empty() && cache.exif.size() > 8 && cache.exif.size() < 65532) {
		exif_chunk = malloc(cache.exif.size() + 6);
		if (exif_chunk != NULL) {
			memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
			*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(cache.exif.size() + 4);
			memcpy((uint8_t*)exif_chunk + 10, cache.exif.data() + 4, cache.exif.size() - 4);
		}
	}

	if (!has_animation)
		DeleteCacheInternal();

	return pPixelData;
}

void* JxlReader::ReadCachedImage(const wchar_t* fileName,
	int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory)
{
	CScopedJxlLock lock(s_jxlLock);
	exif_chunk = NULL;
	outOfMemory = false;
	if (cache.decoder.get() == NULL || !MatchesCachedJxlFile(fileName, cache.fileName)) {
		return NULL;
	}
	return DecodeLocked(fileName, width, height, nchannels, has_animation, frame_count, frame_time,
		exif_chunk, outOfMemory, NULL, 0);
}

void* JxlReader::ReadImage(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const wchar_t* fileName,
	const void* buffer,
	int sizebytes)
{
	CScopedJxlLock lock(s_jxlLock);
	if (cache.decoder.get() != NULL && !MatchesCachedJxlFile(fileName, cache.fileName)) {
		DeleteCacheInternal();
	}
	if (cache.decoder.get() == NULL) {
		cache.fileName = (fileName != NULL) ? fileName : L"";
	}
	return DecodeLocked(fileName, width, height, nchannels, has_animation, frame_count, frame_time,
		exif_chunk, outOfMemory, buffer, sizebytes);
}

void JxlReader::DeleteCacheInternal() {
	ICCProfileTransform::DeleteTransform(cache.transform);
	cache = jxl_cache{};
}

void JxlReader::DeleteCache() {
	CScopedJxlLock lock(s_jxlLock);
	DeleteCacheInternal();
}

void JxlReader::DeleteCacheIfFile(const wchar_t* fileName) {
	CScopedJxlLock lock(s_jxlLock);
	if (MatchesCachedJxlFile(fileName, cache.fileName)) {
		DeleteCacheInternal();
	}
}
