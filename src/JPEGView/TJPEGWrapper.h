
#pragma once

#include "libjpeg-turbo\include\turbojpeg.h"

class TurboJpeg
{
public:
	// Returns data in the form BGRBGR**********BGR000 where the zeros are padding to 4 byte boundary
	static void * ReadImage(int &width,   // width of the image loaded.
						 int &height,  // height of the image loaded.
						 int &bpp,     // BYTES (not bits) PER PIXEL.
						 TJSAMP &chromoSubsampling, // chromo subsampling of image
						 bool &outOfMemory, // set to true when no memory to read image
						 const void *buffer, // memory address containing jpeg compressed data.
						 int sizebytes, // size of jpeg compressed data.
						 int *pDensityUnits = NULL, // optional JFIF density units (0=aspect, 1=dpi, 2=dpcm)
						 int *pXDensity = NULL,     // optional horizontal pixel density
						 int *pYDensity = NULL);    // optional vertical pixel density

	// Estimates the quality (1..100) of a JPEG stream from its luminance DQT quantization table.
	// Returns -1 if quality cannot be determined (e.g. not a JPEG or tables missing).
	static int EstimateQuality(const void *buffer, int sizebytes);

	// Compress image data into JPEG stream, returns compressed data.
	// The returned buffer must be freed with Free()!
	static void * Compress(const void *buffer, // address of image in memory, format must be 3 bytes per pixel BRGBGR with padding to 4 byte boundary
						 int width, // width of image in pixels
						 int height, // height of image in pixels.
						 int &len, // returns length of compressed data
						 bool &outOfMemory, // returns if out of memory
						 int quality=75, // image quality as a percentage
						 int densityUnits=0, // JFIF density units (0=aspect, 1=dpi, 2=dpcm)
						 int xDensity=1,     // horizontal pixel density
						 int yDensity=1,     // vertical pixel density
						 TJSAMP chromoSamp=TJSAMP_420); // chroma subsampling to use when encoding

	// Free buffer allocated by Compress
	static void Free(void* buffer);
};
