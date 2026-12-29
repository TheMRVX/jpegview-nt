
#pragma once

class WebpReaderWriter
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
		int targetFrameIndex, // desired animation frame index
		const void* buffer, // memory address containing webp compressed data.
		int sizebytes); // size of webp compressed data

	// Decodes directly from the cached animated WebP decoder when fileName matches; returns NULL on cache miss.
	static void* ReadCachedImage(const wchar_t* fileName,
		int targetFrameIndex,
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

	// Compress image data into WEBP stream, returns compressed data.
	static void* Compress(const void* buffer, // 3-byte BGR (4-byte padded) when hasAlpha=false, or 4-byte BGRA when hasAlpha=true
		int width, // width of image in pixels
		int height, // height of image in pixels.
		size_t& len, // returns length of compressed data
		int quality, // image quality as a percentage (ignored if lossless)
		bool lossless, // use lossless compression if true
		bool hasAlpha = false); // preserve alpha channel when true

	static void FreeMemory(void* pointer);

private:
	struct webp_cache;
	static webp_cache cache;
	static void* DecodeCachedFrameLocked(int targetFrameIndex, int& width, int& height, int& nchannels,
		bool& has_animation, int& frame_count, int& frame_time, bool& outOfMemory);
	static void DeleteCacheInternal();
};
