#pragma once

class ICCProfileTransform
{
public:
	enum PixelFormat {
		FORMAT_BGRA,
		FORMAT_RGBA,
		FORMAT_RGBA_16,
		FORMAT_BGR,
		FORMAT_RGB,
		FORMAT_Lab,
		FORMAT_LabA,
	};

	// Create a transform from given ICC Profile (or sRGB when profile is NULL/empty and a custom
	// monitor ICC profile is active) to the active monitor ICC profile (falling back to sRGB).
	static void* CreateTransform(
		const void* profile, // pointer to ICC profile (or NULL/0 for untagged sRGB -> monitor)
		unsigned int size, // size of ICC profile in bytes
		PixelFormat format // format of input pixels
	);

	// Refresh cached monitor ICC profile for the monitor containing hWnd (NULL for primary).
	static void RefreshMonitorProfile(HWND hWnd = NULL);

	// When enabled, transforms target standard sRGB instead of the active monitor ICC profile
	// (used by headless /converttojpeg so output JPEGs stay portable across devices).
	static void ForceSRGBOutput(bool bForceSRGB);

	// Apply color transform to image. Returns true on success, false otherwise.
	static bool DoTransform(
		void* transform, // ICCP transform
		const void* inputBuffer, // 4-byte BGRA/RGBA, 8-byte RGBA16, or 3-byte BGR/RGB/Lab input
		void* outputBuffer, // 4-byte BGRA or 3-byte BGR output
		unsigned int width, // width of image in pixels
		unsigned int height, // height of image in pixels
		unsigned int stride=0 // number of bytes per row of pixels in the input, 0 for tightly packed
	);

	// Free memory associated with the given transform
	static void DeleteTransform(void* transform);

	static void* CreateLabTransform(PixelFormat format);
};
