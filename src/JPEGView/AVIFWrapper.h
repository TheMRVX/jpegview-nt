
#pragma once

#include <vector>

class AvifReader
{
public:
	// Returns data in 4 byte BGRA
	static void* ReadImage(int& width,   // width of the image loaded.
		int& height,  // height of the image loaded.
		int& bpp,     // BYTES (not bits) PER PIXEL.
		bool& has_animation,     // if the image is animated
		int frame_index, // index of frame
		int& frame_count, // number of frames
		int& frame_time, // frame duration in milliseconds
		void*& exif_chunk, // Pointer to Exif data (must be freed by caller)
		bool& outOfMemory, // set to true when no memory to read image
		const wchar_t* fileName, // file path used to key the animated decoder cache
		const void* buffer, // memory address containing avif compressed data.
		int sizebytes); // size of avif compressed data

	// Decodes directly from the cached animated AVIF decoder when fileName matches; returns NULL on cache miss.
	static void* ReadCachedImage(const wchar_t* fileName,
		int& width,
		int& height,
		int& bpp,
		bool& has_animation,
		int frame_index,
		int& frame_count,
		int& frame_time,
		void*& exif_chunk,
		bool& outOfMemory);

	static void DeleteCache();
	static void DeleteCacheIfFile(const wchar_t* fileName);

private:
	struct avif_cache;
	static avif_cache cache;
	static void* DecodeLocked(int& width, int& height, int& nchannels, bool& has_animation,
		int frame_index, int& frame_count, int& frame_time, void*& exif_chunk, bool& outOfMemory,
		const void* buffer, int sizebytes);
	static void DeleteCacheInternal();
};
