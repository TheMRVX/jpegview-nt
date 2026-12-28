#pragma once

// lunasvg-based SVG/SVGZ rendering wrapper (lunasvg ベース SVG/SVGZ ラッパー)
class SvgReader
{
public:
	// Render SVG/SVGZ into BGRA pixel data (BGRA ピクセルデータとしてレンダリング)
	// Mutates buffer in place for uncompressed SVG to disable <image> elements (buffer を直接書き換え)
	// Returns: allocated BGRA buffer (new unsigned char[]), or NULL on failure (失敗時 NULL)
	static void* ReadImage(int& width, int& height, int& bpp,
		bool& outOfMemory, void* buffer, int sizebytes);

private:
	// Compute optimal render size fitted to screen dimensions (画面サイズに基づく最適サイズ計算)
	static void CalculateFitSize(float svgWidth, float svgHeight,
		int& outWidth, int& outHeight);

	// Decompress SVGZ (gzip-compressed SVG) (SVGZ を展開)
	// Returns NULL if decompressed size exceeds MAX_SVG_FILE_SIZE or gzip is invalid (上限超過・不正時は NULL)
	static unsigned char* DecompressSvgz(const void* data,
		int size, unsigned long& outSize);

	// Strip/disable <image> elements before rendering (<image> 要素を描画対象から外す)
	// Prevents external file access (UNC/NTLM leaks) and embedded image decoding (外部参照・埋め込み復号を防止)
	static void DisableImageElements(char* data, size_t size);
};
