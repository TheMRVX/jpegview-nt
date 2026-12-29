#pragma once

#include <cstdint>

// Struct/enum definitions follow Microsoft DirectDraw Surface (DDS) documentation:
// https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dds-header

enum DDS_PIXEL_FORMAT_FLAGS : DWORD {
    PF_ALPHAPIXELS = 0x1,
    PF_ALPHA = 0x2,
    PF_FOURCC = 0x4,
    PF_PALETTEINDEXED8 = 0x20,
    PF_RGB = 0x40,
    PF_YUV = 0x200,
    PF_LUMINANCE = 0x20000
};

#ifndef MAKEFOURCC
#define MAKEFOURCC(ch0, ch1, ch2, ch3) \
    (static_cast<uint32_t>(static_cast<uint8_t>(ch0)) \
    | (static_cast<uint32_t>(static_cast<uint8_t>(ch1)) << 8) \
    | (static_cast<uint32_t>(static_cast<uint8_t>(ch2)) << 16) \
    | (static_cast<uint32_t>(static_cast<uint8_t>(ch3)) << 24))
#endif

enum DDS_FOURCC : DWORD {
    FOURCC_DXT1 = MAKEFOURCC('D', 'X', 'T', '1'),
    FOURCC_DXT2 = MAKEFOURCC('D', 'X', 'T', '2'),
    FOURCC_DXT3 = MAKEFOURCC('D', 'X', 'T', '3'),
    FOURCC_DXT4 = MAKEFOURCC('D', 'X', 'T', '4'),
    FOURCC_DXT5 = MAKEFOURCC('D', 'X', 'T', '5'),
    FOURCC_BC4U = MAKEFOURCC('B', 'C', '4', 'U'),
    FOURCC_BC4S = MAKEFOURCC('B', 'C', '4', 'S'),
    FOURCC_BC5U = MAKEFOURCC('B', 'C', '5', 'U'),
    FOURCC_BC5S = MAKEFOURCC('B', 'C', '5', 'S'),
    FOURCC_DX10 = MAKEFOURCC('D', 'X', '1', '0'),
    FOURCC_ATI1 = MAKEFOURCC('A', 'T', 'I', '1'),
    FOURCC_ATI2 = MAKEFOURCC('A', 'T', 'I', '2')
};

enum DDS_DXGI_FORMAT : DWORD {
    DF_UNKNOWN = 0,
    DF_R8G8B8A8_TYPELESS = 27,
    DF_R8G8B8A8_UNORM = 28,
    DF_R8G8B8A8_UNORM_SRGB = 29,
    DF_R8_TYPELESS = 60,
    DF_R8_UNORM = 61,
    DF_BC1_TYPELESS = 70,
    DF_BC1_UNORM = 71,
    DF_BC1_UNORM_SRGB = 72,
    DF_BC2_TYPELESS = 73,
    DF_BC2_UNORM = 74,
    DF_BC2_UNORM_SRGB = 75,
    DF_BC3_TYPELESS = 76,
    DF_BC3_UNORM = 77,
    DF_BC3_UNORM_SRGB = 78,
    DF_BC4_TYPELESS = 79,
    DF_BC4_UNORM = 80,
    DF_BC4_SNORM = 81,
    DF_BC5_TYPELESS = 82,
    DF_BC5_UNORM = 83,
    DF_BC5_SNORM = 84,
    DF_B8G8R8A8_UNORM = 87,
    DF_B8G8R8X8_UNORM = 88,
    DF_B8G8R8A8_TYPELESS = 90,
    DF_B8G8R8A8_UNORM_SRGB = 91,
    DF_B8G8R8X8_TYPELESS = 92,
    DF_B8G8R8X8_UNORM_SRGB = 93,
    DF_BC6H_TYPELESS = 94,
    DF_BC6H_UF16 = 95,
    DF_BC6H_SF16 = 96,
    DF_BC7_TYPELESS = 97,
    DF_BC7_UNORM = 98,
    DF_BC7_UNORM_SRGB = 99
};

struct DDS_PIXELFORMAT {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwFourCC;
    DWORD dwRGBBitCount;
    DWORD dwRBitMask;
    DWORD dwGBitMask;
    DWORD dwBBitMask;
    DWORD dwABitMask;
};

struct DDS_HEADER {
    DWORD           dwSize;
    DWORD           dwFlags;
    DWORD           dwHeight;
    DWORD           dwWidth;
    DWORD           dwPitchOrLinearSize;
    DWORD           dwDepth;
    DWORD           dwMipMapCount;
    DWORD           dwReserved1[11];
    DDS_PIXELFORMAT pixelFormat;
    DWORD           dwCaps;
    DWORD           dwCaps2;
    DWORD           dwCaps3;
    DWORD           dwCaps4;
    DWORD           dwReserved2;
};

struct DDS_DXT10_HEADER {
    DWORD dxgiFormat;
    DWORD resourceDimension;
    UINT  miscFlag;
    UINT  arraySize;
    UINT  miscFlags2;
};

class DDSWrapper {
public:
    // Decodes the top-level surface of a DDS file into a 32bpp straight-alpha BGRA buffer
    // allocated with new(std::nothrow) uint8_t[] (matching ~CJPEGImage() delete[]).
    // Returns NULL on failure or unsupported format.
    static void* ReadImage(int& nWidth, int& nHeight, bool& bOutOfMemory, LPCTSTR strFileName);

private:
    static uint8_t* HandleDDSRGB(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory);
    static uint8_t* HandleLuminance(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory);
    static uint8_t* HandleAlphaOnly(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory);
    static uint8_t* HandlePaletteIndexed(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory);
    static uint8_t* HandleFourCC(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory);
    static uint8_t* HandleDXT10(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory);
};
