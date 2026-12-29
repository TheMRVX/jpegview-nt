#include "stdafx.h"

#include "PNGWrapper.h"

#ifndef WINXP
#include "png.h"
#include "MaxImageDef.h"
#include "ICCProfileTransform.h"
#include <stdexcept>
#include <new>
#include <string>
#include <vector>

// Uncomment to build without APNG support
//#undef PNG_APNG_SUPPORTED

/*
 * Modified from "load4apng.c"
 * Original: https://sourceforge.net/projects/apng/files/libpng/examples/
 *
 * loads APNG from memory one frame at a time (32bpp), restarts when done
 * including frames composition.
 *
 * needs apng-patched libpng.
 *
 * Copyright (c) 2012-2014 Max Stepin
 * maxst at users.sourceforge.net
 *
 * zlib license
 * ------------
 *
 * This software is provided 'as-is', without any express or implied
 * warranty.  In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 *
 */

struct PngReader::png_cache {
	png_structp png_ptr;
	png_infop info_ptr;
	png_uint_32 w0;
	png_uint_32 h0;
	png_uint_32 x0;
	png_uint_32 y0;
	unsigned short delay_num;
	unsigned short delay_den;
	unsigned char dop;
	unsigned char bop;
	unsigned int first;
	bool hidden_skipped;
	png_bytepp rows_image;
	png_bytepp rows_frame;
	unsigned char* p_image;
	unsigned char* p_frame;
	unsigned char* p_temp;
	size_t size;
	unsigned int width;
	unsigned int height;
	unsigned int channels;
	unsigned int frame_index;
	png_uint_32 frame_count;
	void* buffer;
	size_t buffer_size;
	size_t buffer_offset;
	void* transform;
	std::wstring fileName;
	std::vector<unsigned char> icc_profile;
};

PngReader::png_cache PngReader::cache;

// PNG decoder static cache lock (RAII pattern prevents deadlocks on error/exception paths)
class CPngLock {
public:
	CPngLock() { ::InitializeCriticalSection(&m_cs); }
	~CPngLock() { ::DeleteCriticalSection(&m_cs); }
	CRITICAL_SECTION m_cs;
};

class CScopedPngLock {
public:
	explicit CScopedPngLock(CPngLock& lock) : m_cs(lock.m_cs) { ::EnterCriticalSection(&m_cs); }
	~CScopedPngLock() { ::LeaveCriticalSection(&m_cs); }
	CScopedPngLock(const CScopedPngLock&) = delete;
	CScopedPngLock& operator=(const CScopedPngLock&) = delete;
private:
	CRITICAL_SECTION& m_cs;
};

static CPngLock s_pngLock;

static bool MatchesCachedPngFile(const wchar_t* fileName, const std::wstring& cachedFileName) {
	return fileName != NULL && !cachedFileName.empty() && _wcsicmp(cachedFileName.c_str(), fileName) == 0;
}

#ifdef PNG_APNG_SUPPORTED
void BlendOver(unsigned char** rows_dst, unsigned char** rows_src, unsigned int x, unsigned int y, unsigned int w, unsigned int h)
{
	unsigned int i, j;
	int u, v, al;

	for (j = 0; j < h; j++)
	{
		unsigned char* sp = rows_src[j];
		unsigned char* dp = rows_dst[j + y] + (size_t)x * 4;

		for (i = 0; i < w; i++, sp += 4, dp += 4)
		{
			if (sp[3] == 255)
				memcpy(dp, sp, 4);
			else if (sp[3] != 0)
			{
				if (dp[3] != 0)
				{
					u = sp[3] * 255;
					v = (255 - sp[3]) * dp[3];
					al = u + v;
					dp[0] = (sp[0] * u + dp[0] * v) / al;
					dp[1] = (sp[1] * u + dp[1] * v) / al;
					dp[2] = (sp[2] * u + dp[2] * v) / al;
					dp[3] = al / 255;
				}
				else
					memcpy(dp, sp, 4);
			}
		}
	}
}
#endif

// longjmp invariant: ReadNextFrame MUST NOT declare C++ objects with non-trivial destructors
// across setjmp(png_jmpbuf(cache.png_ptr)).
void* PngReader::ReadNextFrame(bool produceOutput, void** exif_chunk, png_uint_32* exif_size)
{
	unsigned int j;
	// libpng reports decoding errors by longjmp; install jmp_buf in this active stack frame
	if (setjmp(png_jmpbuf(cache.png_ptr)))
	{
		DeleteCacheInternal(true);
		return NULL;
	}
	if (exif_chunk != NULL && exif_size != NULL) {
		png_get_eXIf_1(cache.png_ptr, cache.info_ptr, exif_size, (png_bytep*)exif_chunk);
	}
#ifdef PNG_APNG_SUPPORTED
	if (cache.first != 0 && !cache.hidden_skipped)
	{
		// Hidden default image (IDAT) is not part of the animation; consume and discard it
		// without modifying the canvas or advancing frame_index.
		png_read_frame_head(cache.png_ptr, cache.info_ptr);
		png_read_image(cache.png_ptr, cache.rows_frame);
		cache.hidden_skipped = true;
	}
	if (png_get_valid(cache.png_ptr, cache.info_ptr, PNG_INFO_acTL))
	{
		png_read_frame_head(cache.png_ptr, cache.info_ptr);
		png_get_next_frame_fcTL(cache.png_ptr, cache.info_ptr, &cache.w0, &cache.h0, &cache.x0, &cache.y0, &cache.delay_num, &cache.delay_den, &cache.dop, &cache.bop);
	}
	// Bounds invariant: validate untrusted fcTL sub-rect fits inside canvas without unsigned wraparound.
	if (cache.w0 == 0 || cache.h0 == 0 ||
		cache.x0 > cache.width || cache.y0 > cache.height ||
		cache.w0 > cache.width - cache.x0 || cache.h0 > cache.height - cache.y0)
	{
		DeleteCacheInternal(true);
		return NULL;
	}
	if (cache.frame_index == 0)
	{
		cache.bop = PNG_BLEND_OP_SOURCE;
		if (cache.dop == PNG_DISPOSE_OP_PREVIOUS)
			cache.dop = PNG_DISPOSE_OP_BACKGROUND;
	}
#else
	if (cache.w0 == 0 || cache.h0 == 0 ||
		cache.x0 > cache.width || cache.y0 > cache.height ||
		cache.w0 > cache.width - cache.x0 || cache.h0 > cache.height - cache.y0)
	{
		DeleteCacheInternal(true);
		return NULL;
	}
#endif
	png_read_image(cache.png_ptr, cache.rows_frame);

#ifdef PNG_APNG_SUPPORTED
	if (cache.dop == PNG_DISPOSE_OP_PREVIOUS)
		memcpy(cache.p_temp, cache.p_image, cache.size);

	if (cache.bop == PNG_BLEND_OP_OVER)
		BlendOver(cache.rows_image, cache.rows_frame, cache.x0, cache.y0, cache.w0, cache.h0);
	else
#endif
		for (j = 0; j < cache.h0; j++)
			memcpy(cache.rows_image[j + cache.y0] + (size_t)cache.x0 * 4, cache.rows_frame[j], (size_t)cache.w0 * 4);

	void* result = (void*)1;
	if (produceOutput) {
		// Ownership & bounds invariant: BeginReading() enforces width/height <= MAX_IMAGE_DIMENSION,
		// width * height <= MAX_IMAGE_PIXELS (500M px on x64), and channels == 4, so nPixelBytes
		// cannot overflow size_t. Allocate with new[] because CJPEGImage::~CJPEGImage() frees with delete[].
		size_t nPixelBytes = (size_t)cache.width * (size_t)cache.height * (size_t)cache.channels;
		unsigned char* pixels = new(std::nothrow) unsigned char[nPixelBytes];
		if (pixels == NULL)
			return NULL;
		size_t rowBytes = (size_t)cache.width * (size_t)cache.channels;
		for (j = 0; j < cache.height; j++)
			memcpy(pixels + (size_t)j * rowBytes, cache.rows_image[j], rowBytes);
		result = pixels;
	}

#ifdef PNG_APNG_SUPPORTED
	if (cache.dop == PNG_DISPOSE_OP_PREVIOUS)
		memcpy(cache.p_image, cache.p_temp, cache.size);
	else if (cache.dop == PNG_DISPOSE_OP_BACKGROUND)
		for (j = 0; j < cache.h0; j++)
			memset(cache.rows_image[j + cache.y0] + (size_t)cache.x0 * 4, 0, (size_t)cache.w0 * 4);
#endif
	if (cache.frame_count > 0) {
		cache.frame_index++;
		cache.frame_index %= cache.frame_count;
	}
	return result;
}

// longjmp invariant: BeginReading MUST NOT declare C++ objects with non-trivial destructors
// or throw exceptions across setjmp(png_jmpbuf(png_ptr)). All heap pointers live in LocalPngAlloc
// accessed via pointer so cleanup after longjmp is deterministic.
bool PngReader::BeginReading(void* buffer, size_t sizebytes, bool& outOfMemory, unsigned char** outIccPtr, unsigned int* outIccLen)
{
	struct LocalPngAlloc {
		png_structp png_ptr;
		png_infop info_ptr;
		unsigned char* p_image;
		unsigned char* p_frame;
		unsigned char* p_temp;
		png_bytepp rows_image;
		png_bytepp rows_frame;
	};
	LocalPngAlloc alloc = { 0 };
	LocalPngAlloc* pAlloc = &alloc;
	(void)buffer;
	(void)sizebytes;

	if (outIccPtr != NULL) *outIccPtr = NULL;
	if (outIccLen != NULL) *outIccLen = 0;

	pAlloc->png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	if (pAlloc->png_ptr == NULL)
		return false;
	pAlloc->info_ptr = png_create_info_struct(pAlloc->png_ptr);
	if (pAlloc->info_ptr == NULL) {
		png_destroy_read_struct(&pAlloc->png_ptr, NULL, NULL);
		return false;
	}

	if (setjmp(png_jmpbuf(pAlloc->png_ptr)))
	{
		free(pAlloc->rows_frame);
		free(pAlloc->rows_image);
		free(pAlloc->p_temp);
		free(pAlloc->p_frame);
		free(pAlloc->p_image);
		png_destroy_read_struct(&pAlloc->png_ptr, &pAlloc->info_ptr, NULL);
		return false;
	}

	// skip png signature since we already checked it
	png_set_sig_bytes(pAlloc->png_ptr, 8);
	// custom read function so we can read from memory
	png_rw_ptr read_data_fn = [](png_structp png_ptr, png_bytep outbuffer, png_size_t bytesToRead)
	{
		png_voidp io_ptr = png_get_io_ptr(png_ptr);
		if (io_ptr == NULL)
			png_error(png_ptr, "png_get_io_ptr returned NULL");
		else if (cache.buffer_offset > cache.buffer_size || bytesToRead > cache.buffer_size - cache.buffer_offset)
			png_error(png_ptr, "Attempted to read out of bounds");
		else
		{
			memcpy(outbuffer, (char*)io_ptr + cache.buffer_offset, bytesToRead);
			cache.buffer_offset += bytesToRead;
		}
	};
	png_set_read_fn(pAlloc->png_ptr, (char*)cache.buffer, read_data_fn);
	png_read_info(pAlloc->png_ptr, pAlloc->info_ptr);
	png_set_expand(pAlloc->png_ptr);
	png_set_strip_16(pAlloc->png_ptr);
	png_set_gray_to_rgb(pAlloc->png_ptr);
	png_set_add_alpha(pAlloc->png_ptr, 0xff, PNG_FILLER_AFTER);
	png_set_bgr(pAlloc->png_ptr);
	(void)png_set_interlace_handling(pAlloc->png_ptr);
	png_read_update_info(pAlloc->png_ptr, pAlloc->info_ptr);

	unsigned int width = png_get_image_width(pAlloc->png_ptr, pAlloc->info_ptr);
	unsigned int height = png_get_image_height(pAlloc->png_ptr, pAlloc->info_ptr);
	if (width == 0 || height == 0 || width > MAX_IMAGE_DIMENSION || height > MAX_IMAGE_DIMENSION) {
		png_destroy_read_struct(&pAlloc->png_ptr, &pAlloc->info_ptr, NULL);
		return false;
	}
	if ((double)width * (double)height > MAX_IMAGE_PIXELS) {
		png_destroy_read_struct(&pAlloc->png_ptr, &pAlloc->info_ptr, NULL);
		outOfMemory = true;
		return false;
	}
	unsigned int channels = png_get_channels(pAlloc->png_ptr, pAlloc->info_ptr);
	if (channels != 4)
	{
		png_destroy_read_struct(&pAlloc->png_ptr, &pAlloc->info_ptr, NULL);
		return false;
	}

	size_t rowbytes = png_get_rowbytes(pAlloc->png_ptr, pAlloc->info_ptr);
	size_t size = (size_t)height * rowbytes;
	// Zero-initialize canvas buffers so transparent/partial APNG frames never bleed uninitialized memory.
	pAlloc->p_image = (unsigned char*)calloc(1, size);
	pAlloc->p_frame = (unsigned char*)calloc(1, size);
	pAlloc->p_temp = (unsigned char*)calloc(1, size);
	pAlloc->rows_image = (png_bytepp)malloc((size_t)height * sizeof(png_bytep));
	pAlloc->rows_frame = (png_bytepp)malloc((size_t)height * sizeof(png_bytep));
	if (pAlloc->p_image && pAlloc->p_frame && pAlloc->p_temp && pAlloc->rows_image && pAlloc->rows_frame)
	{
		png_uint_32 frames = 1;
		png_uint_32 x0 = 0;
		png_uint_32 y0 = 0;
		png_uint_32 w0 = width;
		png_uint_32 h0 = height;
#ifdef PNG_APNG_SUPPORTED
		png_uint_32 plays = 0;
		unsigned short delay_num = 1;
		unsigned short delay_den = 10;
		unsigned char dop = 0;
		unsigned char bop = 0;
		unsigned int first = (png_get_first_frame_is_hidden(pAlloc->png_ptr, pAlloc->info_ptr) != 0) ? 1 : 0;
		if (png_get_valid(pAlloc->png_ptr, pAlloc->info_ptr, PNG_INFO_acTL))
			png_get_acTL(pAlloc->png_ptr, pAlloc->info_ptr, &frames, &plays);
#endif
		if (frames == 0) {
			free(pAlloc->rows_frame);
			free(pAlloc->rows_image);
			free(pAlloc->p_temp);
			free(pAlloc->p_frame);
			free(pAlloc->p_image);
			png_destroy_read_struct(&pAlloc->png_ptr, &pAlloc->info_ptr, NULL);
			return false;
		}

		for (unsigned int j = 0; j < height; j++)
			pAlloc->rows_image[j] = pAlloc->p_image + (size_t)j * rowbytes;

		for (unsigned int j = 0; j < height; j++)
			pAlloc->rows_frame[j] = pAlloc->p_frame + (size_t)j * rowbytes;

		// Extract embedded iCCP chunk pointer (owned by info_ptr while alive).
		png_charp icc_name = NULL;
		int compression_type = 0;
		png_bytep icc_prof = NULL;
		png_uint_32 icc_len = 0;
		if (png_get_iCCP(pAlloc->png_ptr, pAlloc->info_ptr, &icc_name, &compression_type, &icc_prof, &icc_len) == PNG_INFO_iCCP &&
			icc_prof != NULL && icc_len > 0) {
			if (outIccPtr != NULL) *outIccPtr = icc_prof;
			if (outIccLen != NULL) *outIccLen = icc_len;
		}

#ifdef PNG_APNG_SUPPORTED
		cache.bop = bop;
		cache.delay_den = delay_den;
		cache.delay_num = delay_num;
		cache.dop = dop;
		cache.first = first;
		cache.hidden_skipped = false;
#endif
		cache.channels = channels;
		cache.h0 = h0;
		cache.height = height;
		cache.info_ptr = pAlloc->info_ptr;
		cache.png_ptr = pAlloc->png_ptr;
		cache.p_image = pAlloc->p_image;
		cache.p_frame = pAlloc->p_frame;
		cache.p_temp = pAlloc->p_temp;
		cache.rows_frame = pAlloc->rows_frame;
		cache.rows_image = pAlloc->rows_image;
		cache.size = size;
		cache.w0 = w0;
		cache.width = width;
		cache.x0 = x0;
		cache.y0 = y0;
		cache.frame_index = 0;
		cache.frame_count = frames;
		return true;
	}
	outOfMemory = true;
	free(pAlloc->p_image);
	free(pAlloc->rows_image);
	free(pAlloc->rows_frame);
	free(pAlloc->p_frame);
	free(pAlloc->p_temp);
	png_destroy_read_struct(&pAlloc->png_ptr, &pAlloc->info_ptr, NULL);
	return false;
}

// Caller must hold s_pngLock.
void* PngReader::DecodeTargetFrameLocked(int targetFrameIndex,
	int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory)
{
	exif_chunk = NULL;
	outOfMemory = false;

	auto initDecoder = [&]() -> bool {
		DeleteCacheInternal(false);
		unsigned char* iccPtr = NULL;
		unsigned int iccLen = 0;
		if (!cache.buffer || !BeginReading(cache.buffer, cache.buffer_size, outOfMemory, &iccPtr, &iccLen)) {
			DeleteCacheInternal(true);
			return false;
		}
		if (iccPtr != NULL && iccLen > 0) {
			cache.icc_profile.assign(iccPtr, iccPtr + iccLen);
		} else {
			cache.icc_profile.clear();
		}
		cache.transform = ICCProfileTransform::CreateTransform(
			cache.icc_profile.empty() ? NULL : cache.icc_profile.data(),
			(unsigned int)cache.icc_profile.size(),
			ICCProfileTransform::FORMAT_BGRA);
		return true;
	};

	if (!cache.png_ptr) {
		if (!initDecoder()) {
			return NULL;
		}
	}

	unsigned int targetFrame = (cache.frame_count > 0 && targetFrameIndex >= 0)
		? (unsigned int)(targetFrameIndex % cache.frame_count)
		: 0;
	if (targetFrame < cache.frame_index) {
		if (!initDecoder()) {
			return NULL;
		}
	}

	while (cache.frame_index < targetFrame) {
		void* stepOk = ReadNextFrame(false, NULL, NULL);
		if (stepOk == NULL) {
			return NULL;
		}
	}

	void* exif = NULL;
	unsigned int exif_size = 0;
	void* pixels = ReadNextFrame(true, &exif, &exif_size);
	if (pixels == NULL) {
		// On a decoding error ReadNextFrame may have freed libpng structures that exif points into.
		return NULL;
	}

	width = cache.width;
	height = cache.height;
	nchannels = cache.channels;
	has_animation = (cache.frame_count > 1);
	frame_count = cache.frame_count;

	// Transform the fresh output buffer only (never cache.p_image, so APNG blending stays in source space).
	if (cache.transform != NULL) {
		ICCProfileTransform::DoTransform(cache.transform, pixels, pixels, width, height);
	}

	// https://wiki.mozilla.org/APNG_Specification
	// "If the denominator is 0, it is to be treated as if it were 100"
	if (!cache.delay_den)
		cache.delay_den = 100;
	frame_time = (int)(1000.0 * cache.delay_num / cache.delay_den);

	if (exif_size > 8 && exif_size < 65528 && exif != NULL) {
		exif_chunk = malloc(exif_size + 10);
		if (exif_chunk != NULL) {
			memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
			*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(exif_size + 8);
			memcpy((uint8_t*)exif_chunk + 10, exif, exif_size);
		}
	}
	if (!has_animation)
		DeleteCacheInternal(true);

	return pixels;
}

void* PngReader::ReadCachedImage(const wchar_t* fileName,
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
	CScopedPngLock lock(s_pngLock);
	exif_chunk = NULL;
	outOfMemory = false;
	if (!cache.png_ptr || !cache.buffer || !MatchesCachedPngFile(fileName, cache.fileName)) {
		return NULL;
	}
	return DecodeTargetFrameLocked(targetFrameIndex, width, height, nchannels,
		has_animation, frame_count, frame_time, exif_chunk, outOfMemory);
}

void* PngReader::ReadImage(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const wchar_t* fileName,
	int targetFrameIndex,
	void* buffer,
	size_t sizebytes)
{
	CScopedPngLock lock(s_pngLock);
	exif_chunk = NULL;
	outOfMemory = false;

	if (!cache.buffer || !MatchesCachedPngFile(fileName, cache.fileName)) {
		DeleteCacheInternal(true);
		if (buffer == NULL || sizebytes < 8) {
			return NULL;
		}
		cache.buffer = malloc(sizebytes - 8);
		if (!cache.buffer) {
			outOfMemory = true;
			return NULL;
		}
		// copy everything except the PNG signature (first 8 bytes)
		memcpy(cache.buffer, (char*)buffer + 8, sizebytes - 8);
		cache.buffer_size = sizebytes - 8;
		cache.buffer_offset = 0;
		cache.fileName = (fileName != NULL) ? fileName : L"";
	}

	return DecodeTargetFrameLocked(targetFrameIndex, width, height, nchannels,
		has_animation, frame_count, frame_time, exif_chunk, outOfMemory);
}

void PngReader::DeleteCacheInternal(bool free_buffer)
{
	free(cache.rows_frame);
	free(cache.rows_image);
	free(cache.p_temp);
	free(cache.p_frame);
	free(cache.p_image);
	png_destroy_read_struct(&cache.png_ptr, &cache.info_ptr, NULL);
	ICCProfileTransform::DeleteTransform(cache.transform);

	cache.w0 = 0;
	cache.h0 = 0;
	cache.x0 = 0;
	cache.y0 = 0;
	cache.delay_num = 0;
	cache.delay_den = 0;
	cache.dop = 0;
	cache.bop = 0;
	cache.first = 0;
	cache.hidden_skipped = false;
	cache.rows_image = NULL;
	cache.rows_frame = NULL;
	cache.p_image = NULL;
	cache.p_frame = NULL;
	cache.p_temp = NULL;
	cache.size = 0;
	cache.width = 0;
	cache.height = 0;
	cache.channels = 0;
	cache.frame_index = 0;
	cache.frame_count = 0;
	cache.buffer_offset = 0;
	cache.transform = NULL;
	cache.icc_profile.clear();

	if (free_buffer) {
		free(cache.buffer);
		cache.buffer = NULL;
		cache.buffer_size = 0;
		cache.fileName.clear();
	}
}

void PngReader::DeleteCache() {
	CScopedPngLock lock(s_pngLock);
	DeleteCacheInternal(true);
}

void PngReader::DeleteCacheIfFile(const wchar_t* fileName) {
	CScopedPngLock lock(s_pngLock);
	if (MatchesCachedPngFile(fileName, cache.fileName)) {
		DeleteCacheInternal(true);
	}
}

bool PngReader::MustUseLibpng(const void* bufferIn, size_t sizebytes) {
	const char* buffer = (const char*)bufferIn;

	// GDI+ fails if the uncompressed image size is over INT_MAX
	if (buffer == NULL || sizebytes < 24) {
		return false;
	}
	unsigned int width = _byteswap_ulong(*(unsigned int*)(buffer + 16));
	unsigned int height = _byteswap_ulong(*(unsigned int*)(buffer + 20));
	if (4.0 * width * height > INT_MAX) {
		return true;
	}

	// GDI+ does not support APNG
	// Valid APNGs must have an acTL chunk before the first IDAT chunk, this lets us quickly determine if a PNG is animated
	size_t offset = 8; // skip PNG signature
	while (offset < sizebytes && sizebytes - offset >= 8) {
		if (memcmp(buffer + offset + 4, "acTL", 4) == 0)
			return true;
		if (memcmp(buffer + offset + 4, "IDAT", 4) == 0)
			return false;
		unsigned int chunksize = *(unsigned int*)(buffer + offset);

		// PNG chunk sizes are big-endian and must be converted to little-endian
		chunksize = _byteswap_ulong(chunksize);

		// Prevent infinite loop or size_t wraparound
		if (chunksize > PNG_UINT_31_MAX) return false;
		size_t step = (size_t)chunksize + 12;
		if (step > sizebytes - offset) return false;

		offset += step;
	}
	return false;
}
#else
#define PNG_UINT_31_MAX (0x7fffffff)
#endif

void* PngReader::GetEXIFBlock(void* buffer, size_t sizebytes) {
	size_t offset = 8; // skip PNG signature
	while (offset + 7 < sizebytes) {
		unsigned int chunksize = *(unsigned int*)((char*)buffer + offset);
		// PNG chunk sizes are big-endian and must be converted to little-endian
		chunksize = _byteswap_ulong(chunksize);

		if (memcmp((char*)buffer + offset + 4, "eXIf", 4) == 0 && chunksize < 65528 && offset + chunksize + 7 < sizebytes) {
			void* exif_chunk = malloc(chunksize + 10);
			if (exif_chunk != NULL) {
				memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
				*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(chunksize + 8);
				memcpy((char*)exif_chunk + 10, (char*)buffer + offset + 8, chunksize);
			}
			return exif_chunk;
		}

		// Prevent infinite loop
		if (chunksize > PNG_UINT_31_MAX) return NULL;

		// 12 comes from 4 bytes for chunk size, 4 for chunk name, and 4 for CRC32
		offset += chunksize + 12;
	}
	return NULL;
}
