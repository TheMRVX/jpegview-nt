#include "stdafx.h"
#include "SVGWrapper.h"
#include "MaxImageDef.h"

#ifndef WINXP

#include <shlobj.h>
#include <lunasvg.h>
#include <zlib.h>

// Decompress SVGZ (gzip-compressed SVG) (SVGZ を展開)
// Enforces MAX_SVG_FILE_SIZE on decompressed output; returns NULL on overflow or invalid gzip (上限超過・不正 gzip 時は NULL)
unsigned char* SvgReader::DecompressSvgz(const void* data, int size, unsigned long& outSize) {
	if (size < 2) return NULL;

	// Check gzip magic bytes (0x1F 0x8B) (gzip マジックバイト判定)
	const unsigned char* bytes = (const unsigned char*)data;
	if (bytes[0] != 0x1F || bytes[1] != 0x8B) {
		// Plain uncompressed SVG (通常の非圧縮 SVG)
		return NULL;
	}

	// Allocate output buffer starting at 20x input size, capped at limit (展開先バッファ確保)
	unsigned long bufferSize = min((unsigned long)size * 20, (unsigned long)MAX_SVG_FILE_SIZE);
	unsigned char* buffer = new unsigned char[bufferSize];

	z_stream stream = {};
	stream.next_in = (Bytef*)data;
	stream.avail_in = size;
	stream.next_out = buffer;
	stream.avail_out = bufferSize;

	// Select gzip decoding via inflateInit2 (windowBits = 15 + 16) (gzip 形式を指定)
	int ret = inflateInit2(&stream, 15 + 16);
	if (ret != Z_OK) {
		delete[] buffer;
		return NULL;
	}

	// Inflate stream, growing buffer as needed (必要に応じて拡張して展開)
	while (true) {
		ret = inflate(&stream, Z_NO_FLUSH);
		if (ret == Z_STREAM_END) {
			// Decompression complete (展開完了)
			outSize = stream.total_out;
			inflateEnd(&stream);
			return buffer;
		}
		if (ret != Z_OK && ret != Z_BUF_ERROR) {
			// Decompression error (エラー)
			inflateEnd(&stream);
			delete[] buffer;
			return NULL;
		}

		// Stopping with unused output space indicates truncated input (入力が途中で切れている)
		if (stream.avail_out != 0) {
			inflateEnd(&stream);
			delete[] buffer;
			return NULL;
		}

		// Grow buffer up to limit; reject SVGZ exceeding MAX_SVG_FILE_SIZE (上限まで拡張・超過は拒否)
		if (bufferSize >= MAX_SVG_FILE_SIZE) {
			inflateEnd(&stream);
			delete[] buffer;
			return NULL;
		}
		unsigned long newSize = min(bufferSize * 2, (unsigned long)MAX_SVG_FILE_SIZE);
		unsigned char* newBuffer = new unsigned char[newSize];
		memcpy(newBuffer, buffer, bufferSize);
		delete[] buffer;
		buffer = newBuffer;
		stream.next_out = buffer + bufferSize;
		stream.avail_out = newSize - bufferSize;
		bufferSize = newSize;
	}
}

// Disable <image> elements before rendering (<image> 要素を描画対象から外す)
// lunasvg opens non-data: href targets directly as files (risking SMB/NTLM leaks via UNC paths),
// and decodes data: URIs using bundled stb_image (which has known vulnerabilities, e.g. in GIF).
// Rename tag to same-length unknown element "<_mage" so lunasvg skips it (同長の未知要素名へ置換).
void SvgReader::DisableImageElements(char* data, size_t size) {
	static const char tag[] = "<image";
	const size_t tagLen = sizeof(tag) - 1;
	for (size_t i = 0; i + tagLen < size; i++) {
		if (memcmp(data + i, tag, tagLen) != 0) {
			continue;
		}
		// Match whitespace, '/', or '>' right after name to skip tags like <imageFoo (別名は対象外)
		char next = data[i + tagLen];
		if (next == ' ' || next == '\t' || next == '\r' || next == '\n' || next == '/' || next == '>') {
			data[i + 1] = '_';
		}
	}
}

// Compute optimal render size fitted to screen dimensions (画面サイズに基づく最適サイズ計算)
void SvgReader::CalculateFitSize(float svgWidth, float svgHeight,
	int& outWidth, int& outHeight) {
	// Query primary monitor resolution (プライマリモニタの画面解像度を取得)
	int screenWidth = ::GetSystemMetrics(SM_CXSCREEN);
	int screenHeight = ::GetSystemMetrics(SM_CYSCREEN);

	// Scale while preserving aspect ratio to fit screen (アスペクト比を維持して収める)
	float scaleX = (float)screenWidth / svgWidth;
	float scaleY = (float)screenHeight / svgHeight;
	float scale = min(scaleX, scaleY);

	outWidth = (int)(svgWidth * scale);
	outHeight = (int)(svgHeight * scale);

	// Enforce maximum dimension limit (次元上限チェック)
	if (outWidth > MAX_IMAGE_DIMENSION) {
		float ratio = (float)MAX_IMAGE_DIMENSION / outWidth;
		outWidth = MAX_IMAGE_DIMENSION;
		outHeight = (int)(outHeight * ratio);
	}
	if (outHeight > MAX_IMAGE_DIMENSION) {
		float ratio = (float)MAX_IMAGE_DIMENSION / outHeight;
		outHeight = MAX_IMAGE_DIMENSION;
		outWidth = (int)(outWidth * ratio);
	}
}

void* SvgReader::ReadImage(int& width, int& height, int& bpp,
	bool& outOfMemory, void* buffer, int sizebytes)
{
	// Initialize fallback Japanese font once (フォールバック用日本語フォントの初回初期化)
	static bool fontsInitialized = false;
	if (!fontsInitialized) {
		fontsInitialized = true;

		// Dynamically locate system fonts directory (システムフォントディレクトリの動的取得)
		char fontsDir[MAX_PATH] = {};
		if (FAILED(::SHGetFolderPathA(NULL, CSIDL_FONTS, NULL, 0, fontsDir))) {
			// Fallback to standard Windows fonts path (標準パスを使用)
			strcpy_s(fontsDir, "C:\\Windows\\Fonts");
		}

		// Priority order: Yu Gothic -> Meiryo -> MS Gothic (優先順)
		// Yu Gothic and MS Gothic are Win11 core fonts included on all editions (全エディション同梱)
		// Meiryo is supplemental, usually installed on Japanese locales (日本語環境では通常同梱)
		static const char* fontFiles[] = {
			"YuGothR.ttc",
			"meiryo.ttc",
			"msgothic.ttc",
		};
		for (const char* fontFile : fontFiles) {
			char fontPath[MAX_PATH];
			sprintf_s(fontPath, "%s\\%s", fontsDir, fontFile);
			if (::GetFileAttributesA(fontPath) != INVALID_FILE_ATTRIBUTES) {
				// Register generic families to prevent fallback to fonts lacking Japanese glyphs (generic family 登録)
				lunasvg_add_font_face_from_file("sans-serif", false, false, fontPath);
				lunasvg_add_font_face_from_file("serif", false, false, fontPath);
				lunasvg_add_font_face_from_file("monospace", false, false, fontPath);
				// Fallback when font-family is omitted (font-family 未指定時)
				lunasvg_add_font_face_from_file("", false, false, fontPath);
				break;
			}
		}
	}

	outOfMemory = false;
	width = height = 0;
	bpp = 4;  // BGRA

	if (buffer == NULL || sizebytes <= 0 || sizebytes > MAX_SVG_FILE_SIZE) {
		return NULL;
	}

	char* svgData = (char*)buffer;
	int svgSize = sizebytes;
	unsigned char* decompressedData = NULL;

	// Detect and decompress SVGZ (SVGZ 判定と展開)
	unsigned long decompressedSize = 0;
	decompressedData = DecompressSvgz(buffer, sizebytes, decompressedSize);
	if (decompressedData != NULL) {
		svgData = (char*)decompressedData;
		svgSize = decompressedSize;
	}

	DisableImageElements(svgData, svgSize);

	// Parse SVG document (SVG パース)
	auto document = lunasvg::Document::loadFromData(svgData, svgSize);
	if (decompressedData != NULL) {
		delete[] decompressedData;
	}

	if (document == nullptr) {
		return NULL;
	}

	// Get intrinsic SVG dimensions (SVG サイズ取得)
	float svgWidth = (float)document->width();
	float svgHeight = (float)document->height();

	// Fall back to bounding box when dimensions are unspecified (バウンディングボックスから取得)
	if (svgWidth <= 0 || svgHeight <= 0) {
		auto box = document->boundingBox();
		svgWidth = box.w;
		svgHeight = box.h;
	}

	if (svgWidth <= 0 || svgHeight <= 0) {
		return NULL;
	}

	// Compute screen-fitted render size (画面フィットサイズ計算)
	CalculateFitSize(svgWidth, svgHeight, width, height);

	// Check total pixel limit (ピクセル上限チェック)
	if (abs((double)width * height) > MAX_IMAGE_PIXELS) {
		outOfMemory = true;
		return NULL;
	}

	// Render bitmap on white background: 0xFFFFFFFF (白背景でレンダリング)
	auto bitmap = document->renderToBitmap(width, height, 0xFFFFFFFF);
	if (bitmap.isNull()) {
		outOfMemory = true;
		return NULL;
	}

	// Retrieve rendered pixels; lunasvg outputs ARGB (ARGB 形式で取得)
	const uint32_t* argbData = (const uint32_t*)bitmap.data();
	int pixelCount = width * height;

	// Copy and swap channels to BGRA (BGRA 形式にコピー)
	unsigned char* pPixelData = new unsigned char[pixelCount * 4];
	for (int i = 0; i < pixelCount; i++) {
		uint32_t pixel = argbData[i];
		// Convert ARGB -> BGRA (alpha can be ignored over white background / 白背景なので alpha 無視可)
		pPixelData[i * 4 + 0] = (pixel >> 0) & 0xFF;  // B
		pPixelData[i * 4 + 1] = (pixel >> 8) & 0xFF;  // G
		pPixelData[i * 4 + 2] = (pixel >> 16) & 0xFF; // R
		pPixelData[i * 4 + 3] = (pixel >> 24) & 0xFF; // A
	}

	return pPixelData;
}

#endif  // !WINXP
