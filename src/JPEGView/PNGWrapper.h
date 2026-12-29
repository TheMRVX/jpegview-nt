
#pragma once

class PngReader
{
public:
#ifndef WINXP
	// Returns data in 4 byte BGRA
	static void* ReadImage(int& width,   // width of the image loaded.
		int& height,  // height of the image loaded.
		int& bpp,     // BYTES (not bits) PER PIXEL.
		bool& has_animation,     // if the image is animated
		int& frame_count, // number of frames
		int& frame_time, // frame duration in milliseconds
		void*& exif_chunk, // Pointer to Exif data (must be freed by caller)
		bool& outOfMemory, // set to true when no memory to read image
		const wchar_t* fileName, // file path used to key the animated decoder cache
		int targetFrameIndex, // desired animation frame index
		void* buffer, // memory address containing png compressed data.
		size_t sizebytes); // size of png compressed data

	// Decodes directly from the cached APNG decoder when fileName matches; returns NULL on cache miss.
	static void* ReadCachedImage(const wchar_t* fileName,
		int targetFrameIndex,
		int& width,
		int& height,
		int& bpp,
		bool& has_animation,
		int& frame_count,
		int& frame_time,
		void*& exif_chunk,
		bool& outOfMemory);

	static void DeleteCache();
	static void DeleteCacheIfFile(const wchar_t* fileName);

	// Returns true if PNG is unsupported by GDI+
	static bool MustUseLibpng(const void* buffer, size_t sizebytes);
#endif
	// Get EXIF Block
	static void* GetEXIFBlock(void* buffer, size_t sizebytes);

#ifndef WINXP
private:
	struct png_cache;
	static png_cache cache;
	static bool BeginReading(void* buffer, size_t sizebytes, bool& outOfMemory, unsigned char** outIccPtr, unsigned int* outIccLen);
	static void* ReadNextFrame(bool produceOutput, void** exif_chunk, unsigned int* exif_size);
	static void* DecodeTargetFrameLocked(int targetFrameIndex, int& width, int& height, int& nchannels,
		bool& has_animation, int& frame_count, int& frame_time, void*& exif_chunk, bool& outOfMemory);
	static void DeleteCacheInternal(bool free_buffer);
#endif
};
