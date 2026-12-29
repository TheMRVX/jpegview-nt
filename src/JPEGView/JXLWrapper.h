
#pragma once

#include <vector>

class JxlReader
{
public:
	// Returns data in 4 byte BGRA
	static void* ReadImage(int& width,   // width of the image loaded.
		int& height,  // height of the image loaded.
		int& bpp,     // BYTES (not bits) PER PIXEL.
		bool& has_animation,     // if the image is animated
		int& frame_count, // number of frames
		int& frame_time, // frame duration in milliseconds
		void*& exif, // Pointer to Exif data (must be freed by caller)
		bool& outOfMemory, // set to true when no memory to read image
		const wchar_t* fileName, // file path used to key the animated decoder cache
		const void* buffer, // memory address containing jxl compressed data.
		int sizebytes); // size of jxl compressed data

	// Decodes directly from the cached animated JXL decoder when fileName matches; returns NULL on cache miss.
	static void* ReadCachedImage(const wchar_t* fileName,
		int& width,
		int& height,
		int& bpp,
		bool& has_animation,
		int& frame_count,
		int& frame_time,
		void*& exif,
		bool& outOfMemory);

	static void DeleteCache();
	static void DeleteCacheIfFile(const wchar_t* fileName);

	// Encodes 24-bit BGR DIB (4-byte-padded rows, hasAlpha == false) or
	// 32-bit straight BGRA DIB (hasAlpha == true) to JPEG XL.
	// Caller must free returned buffer with JxlReader::Free().
	static void* Compress(const void* buffer,
		int width,
		int height,
		size_t& len,
		int quality,
		bool lossless,
		bool hasAlpha = false);

	// Losslessly transcodes a JPEG codestream into a JPEG XL container with
	// JPEG reconstruction metadata enabled. Caller must free with JxlReader::Free().
	static void* CompressJPEG(const void* buffer,
		size_t input_len,
		size_t& output_len);

	static void Free(void* buffer);

private:
	struct jxl_cache;
	static jxl_cache cache;
	static bool DecodeJpegXlOneShot(const uint8_t* jxl, size_t size, std::vector<uint8_t>* pixels, int& xsize,
		int& ysize, bool& have_animation, int& frame_count, int& frame_time, std::vector<uint8_t>* icc_profile,
		bool& use_uint16, bool& outOfMemory);
	static void* DecodeLocked(const wchar_t* fileName, int& width, int& height, int& nchannels,
		bool& has_animation, int& frame_count, int& frame_time, void*& exif_chunk, bool& outOfMemory,
		const void* buffer, int sizebytes);
	static void DeleteCacheInternal();
};
