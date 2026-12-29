#include "stdafx.h"
#include "DDSWrapper.h"

#include "BcnDecode.h"
#include "Helpers.h"
#include "MaxImageDef.h"

#include <cstring>
#include <memory>
#include <new>
#include <vector>

static_assert(sizeof(DDS_PIXELFORMAT) == 32, "DDS_PIXELFORMAT must be 32 bytes");
static_assert(sizeof(DDS_HEADER) == 124, "DDS_HEADER must be 124 bytes");
static_assert(sizeof(DDS_DXT10_HEADER) == 20, "DDS_DXT10_HEADER must be 20 bytes");

namespace {

struct ScopedHandle {
    HANDLE h;
    explicit ScopedHandle(HANDLE handle) : h(handle) {}
    ~ScopedHandle() {
        if (h != INVALID_HANDLE_VALUE) {
            ::CloseHandle(h);
        }
    }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
};

// Reads exactly byteCount bytes from hFile in bounded ReadFile chunks (<= 0x7FFFFFFF bytes).
// Returns false on I/O error or unexpected EOF.
bool ReadExact(HANDLE hFile, void* dst, size_t byteCount) {
    uint8_t* out = static_cast<uint8_t*>(dst);
    size_t remaining = byteCount;
    while (remaining > 0) {
        DWORD chunk = (remaining > 0x7FFFFFFFu) ? 0x7FFFFFFFu : static_cast<DWORD>(remaining);
        DWORD readBytes = 0;
        if (!::ReadFile(hFile, out, chunk, &readBytes, NULL) || readBytes != chunk) {
            return false;
        }
        out += readBytes;
        remaining -= readBytes;
    }
    return true;
}

// Extracts trailing zero count (offset) and shifted maximum value (maxVal) from a 32-bit mask.
// Guards shift count strictly below 32 to avoid undefined behavior.
void GetMaskPadding(uint32_t mask, uint32_t& offset, uint32_t& maxVal) {
    if (mask == 0u) {
        offset = 0u;
        maxVal = 0u;
        return;
    }
    uint32_t shift = 0u;
    while (shift < 31u && ((mask >> shift) & 1u) == 0u) {
        shift++;
    }
    offset = shift;
    maxVal = mask >> shift;
}

uint8_t NormalizeChannel(uint32_t value, uint32_t mask, uint32_t offset, uint32_t maxVal) {
    if (maxVal == 0u) {
        return 0u;
    }
    uint32_t v = (value & mask) >> offset;
    return static_cast<uint8_t>(((static_cast<uint64_t>(v) * 255u) + static_cast<uint64_t>(maxVal / 2u)) / static_cast<uint64_t>(maxVal));
}

// Converts premultiplied BGRA (DXT2/DXT4) to straight alpha for CJPEGImage ownership invariants.
void UnpremultiplyBGRA(uint8_t* bgra, size_t pixelCount) {
    for (size_t i = 0; i < pixelCount; i++) {
        size_t idx = i * 4u;
        uint32_t a = bgra[idx + 3u];
        if (a > 0u && a < 255u) {
            uint32_t b = (static_cast<uint32_t>(bgra[idx + 0u]) * 255u + (a / 2u)) / a;
            uint32_t g = (static_cast<uint32_t>(bgra[idx + 1u]) * 255u + (a / 2u)) / a;
            uint32_t r = (static_cast<uint32_t>(bgra[idx + 2u]) * 255u + (a / 2u)) / a;
            bgra[idx + 0u] = static_cast<uint8_t>(b > 255u ? 255u : b);
            bgra[idx + 1u] = static_cast<uint8_t>(g > 255u ? 255u : g);
            bgra[idx + 2u] = static_cast<uint8_t>(r > 255u ? 255u : r);
        }
    }
}

uint32_t ReadLittleEndian(const uint8_t* p, uint32_t byteCount) {
    uint32_t value = 0u;
    for (uint32_t b = 0u; b < byteCount; b++) {
        value |= static_cast<uint32_t>(p[b]) << (b * 8u);
    }
    return value;
}

// Allocates and decodes a BC1-BC7 compressed surface after validating file size before allocation.
// Ownership of the returned new[] buffer transfers to the caller (and ultimately ~CJPEGImage() delete[]).
uint8_t* DecodeBcnSurface(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes,
    int bcnFormat, int inChannels, int bytesPerBlock, bool isSigned, bool premultipliedAlpha,
    bool& bOutOfMemory) {
    const size_t width = static_cast<size_t>(header.dwWidth);
    const size_t height = static_cast<size_t>(header.dwHeight);
    const size_t blocksX = (width + 3u) / 4u;
    const size_t blocksY = (height + 3u) / 4u;
    const uint64_t compressedSize64 = static_cast<uint64_t>(blocksX) * static_cast<uint64_t>(blocksY) * static_cast<uint64_t>(bytesPerBlock);
    if (remainingBytes < compressedSize64 || compressedSize64 == 0u || compressedSize64 > static_cast<uint64_t>(SIZE_MAX)) {
        return NULL;
    }

    const size_t compressedSize = static_cast<size_t>(compressedSize64);
    const size_t outSize = width * height * 4u; // Bounded by MAX_IMAGE_PIXELS (500M px on x64, 100M px on x86)

    std::unique_ptr<uint8_t[]> src(new(std::nothrow) uint8_t[compressedSize]);
    std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
    if (!src || !dst) {
        bOutOfMemory = true;
        return NULL;
    }

    if (!ReadExact(hFile, src.get(), compressedSize)) {
        return NULL;
    }

    DecodeState state{};
    state.xsize = static_cast<int>(width);
    state.ysize = static_cast<int>(height);
    state.xoff = 0;
    state.yoff = 0;
    state.n = bcnFormat;
    state.inNumChannels = inChannels;
    state.outNumChannels = 4;
    state.bytesPerBlock = bytesPerBlock;
    state.isSigned = isSigned;
    state.x = 0;
    state.y = 0;

    if (!ImagingBcnDecode(src.get(), dst.get(), &state, compressedSize)) {
        return NULL;
    }

    if (premultipliedAlpha) {
        UnpremultiplyBGRA(dst.get(), width * height);
    }

    return dst.release();
}

} // namespace

void* DDSWrapper::ReadImage(int& nWidth, int& nHeight, bool& bOutOfMemory, LPCTSTR strFileName) {
    nWidth = 0;
    nHeight = 0;
    bOutOfMemory = false;

    if (strFileName == NULL || strFileName[0] == 0) {
        return NULL;
    }

    // CreateFile supports Windows long paths via LongPathAware.manifest.
    HANDLE rawFile = ::CreateFile(strFileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (rawFile == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    ScopedHandle file(rawFile);

    long long nFileSize = Helpers::GetFileSize(file.h);
    if (nFileSize < 128) {
        return NULL;
    }

    uint8_t magic[4]{};
    if (!ReadExact(file.h, magic, sizeof(magic)) || memcmp(magic, "DDS ", 4) != 0) {
        return NULL;
    }

    DDS_HEADER header{};
    if (!ReadExact(file.h, &header, sizeof(header))) {
        return NULL;
    }

    if (header.dwSize != 124u || header.pixelFormat.dwSize != 32u) {
        return NULL;
    }

    // Enforce ADR-0002 dimension and pixel caps before any allocation.
    if (header.dwWidth == 0u || header.dwHeight == 0u ||
        header.dwWidth > MAX_IMAGE_DIMENSION || header.dwHeight > MAX_IMAGE_DIMENSION) {
        return NULL;
    }
    const uint64_t totalPixels = static_cast<uint64_t>(header.dwWidth) * static_cast<uint64_t>(header.dwHeight);
    if (totalPixels > MAX_IMAGE_PIXELS) {
        bOutOfMemory = true;
        return NULL;
    }

    const uint64_t remainingBytes = static_cast<uint64_t>(nFileSize) - 128u;
    const DWORD pfFlags = header.pixelFormat.dwFlags;
    uint8_t* pixelBuf = NULL;

    // Check PF_FOURCC before PF_RGB because some writers set auxiliary flags alongside FourCC.
    if (pfFlags & PF_FOURCC) {
        if (header.pixelFormat.dwFourCC == FOURCC_DX10) {
            pixelBuf = HandleDXT10(file.h, header, remainingBytes, bOutOfMemory);
        } else {
            pixelBuf = HandleFourCC(file.h, header, remainingBytes, bOutOfMemory);
        }
    } else if (pfFlags & PF_RGB) {
        pixelBuf = HandleDDSRGB(file.h, header, remainingBytes, bOutOfMemory);
    } else if (pfFlags & PF_LUMINANCE) {
        pixelBuf = HandleLuminance(file.h, header, remainingBytes, bOutOfMemory);
    } else if (pfFlags & PF_PALETTEINDEXED8) {
        pixelBuf = HandlePaletteIndexed(file.h, header, remainingBytes, bOutOfMemory);
    } else if (pfFlags & PF_ALPHA) {
        pixelBuf = HandleAlphaOnly(file.h, header, remainingBytes, bOutOfMemory);
    } else {
        return NULL;
    }

    if (pixelBuf == NULL) {
        return NULL;
    }

    nWidth = static_cast<int>(header.dwWidth);
    nHeight = static_cast<int>(header.dwHeight);
    return pixelBuf;
}

uint8_t* DDSWrapper::HandleDDSRGB(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory) {
    const DWORD bitCount = header.pixelFormat.dwRGBBitCount;
    if (bitCount != 8u && bitCount != 16u && bitCount != 24u && bitCount != 32u) {
        return NULL;
    }
    const uint32_t byteCount = bitCount / 8u;
    const size_t width = static_cast<size_t>(header.dwWidth);
    const size_t height = static_cast<size_t>(header.dwHeight);
    const uint64_t rowBytes64 = static_cast<uint64_t>(width) * static_cast<uint64_t>(byteCount);
    const uint64_t requiredBytes = rowBytes64 * static_cast<uint64_t>(height);
    if (remainingBytes < requiredBytes) {
        return NULL;
    }

    const size_t outSize = width * height * 4u;
    std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
    if (!dst) {
        bOutOfMemory = true;
        return NULL;
    }

    uint32_t rOffset = 0u, gOffset = 0u, bOffset = 0u, aOffset = 0u;
    uint32_t rMaxVal = 0u, gMaxVal = 0u, bMaxVal = 0u, aMaxVal = 0u;
    GetMaskPadding(header.pixelFormat.dwRBitMask, rOffset, rMaxVal);
    GetMaskPadding(header.pixelFormat.dwGBitMask, gOffset, gMaxVal);
    GetMaskPadding(header.pixelFormat.dwBBitMask, bOffset, bMaxVal);
    GetMaskPadding(header.pixelFormat.dwABitMask, aOffset, aMaxVal);

    const bool hasAlpha = ((header.pixelFormat.dwFlags & (PF_ALPHAPIXELS | PF_ALPHA)) != 0u) && (aMaxVal != 0u);
    std::vector<uint8_t> row(static_cast<size_t>(rowBytes64));

    for (size_t y = 0; y < height; y++) {
        if (!ReadExact(hFile, row.data(), row.size())) {
            return NULL;
        }
        uint8_t* dstRow = dst.get() + (y * width * 4u);
        for (size_t x = 0; x < width; x++) {
            uint32_t value = ReadLittleEndian(row.data() + (x * byteCount), byteCount);
            dstRow[x * 4u + 0u] = NormalizeChannel(value, header.pixelFormat.dwBBitMask, bOffset, bMaxVal);
            dstRow[x * 4u + 1u] = NormalizeChannel(value, header.pixelFormat.dwGBitMask, gOffset, gMaxVal);
            dstRow[x * 4u + 2u] = NormalizeChannel(value, header.pixelFormat.dwRBitMask, rOffset, rMaxVal);
            dstRow[x * 4u + 3u] = hasAlpha ? NormalizeChannel(value, header.pixelFormat.dwABitMask, aOffset, aMaxVal) : 255u;
        }
    }

    return dst.release();
}

uint8_t* DDSWrapper::HandleLuminance(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory) {
    const DWORD bitCount = header.pixelFormat.dwRGBBitCount;
    if (bitCount != 8u && bitCount != 16u) {
        return NULL;
    }
    const uint32_t byteCount = bitCount / 8u;
    const size_t width = static_cast<size_t>(header.dwWidth);
    const size_t height = static_cast<size_t>(header.dwHeight);
    const uint64_t rowBytes64 = static_cast<uint64_t>(width) * static_cast<uint64_t>(byteCount);
    const uint64_t requiredBytes = rowBytes64 * static_cast<uint64_t>(height);
    if (remainingBytes < requiredBytes) {
        return NULL;
    }

    const size_t outSize = width * height * 4u;
    std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
    if (!dst) {
        bOutOfMemory = true;
        return NULL;
    }

    uint32_t lOffset = 0u, aOffset = 0u;
    uint32_t lMaxVal = 0u, aMaxVal = 0u;
    GetMaskPadding(header.pixelFormat.dwRBitMask, lOffset, lMaxVal);
    GetMaskPadding(header.pixelFormat.dwABitMask, aOffset, aMaxVal);
    const bool hasAlpha = ((header.pixelFormat.dwFlags & (PF_ALPHAPIXELS | PF_ALPHA)) != 0u) && (aMaxVal != 0u);
    std::vector<uint8_t> row(static_cast<size_t>(rowBytes64));

    for (size_t y = 0; y < height; y++) {
        if (!ReadExact(hFile, row.data(), row.size())) {
            return NULL;
        }
        uint8_t* dstRow = dst.get() + (y * width * 4u);
        for (size_t x = 0; x < width; x++) {
            uint32_t value = ReadLittleEndian(row.data() + (x * byteCount), byteCount);
            uint8_t l = (lMaxVal != 0u)
                ? NormalizeChannel(value, header.pixelFormat.dwRBitMask, lOffset, lMaxVal)
                : (byteCount == 1u ? static_cast<uint8_t>(value) : static_cast<uint8_t>(value >> 8u));
            uint8_t a = hasAlpha ? NormalizeChannel(value, header.pixelFormat.dwABitMask, aOffset, aMaxVal) : 255u;
            dstRow[x * 4u + 0u] = l;
            dstRow[x * 4u + 1u] = l;
            dstRow[x * 4u + 2u] = l;
            dstRow[x * 4u + 3u] = a;
        }
    }

    return dst.release();
}

uint8_t* DDSWrapper::HandleAlphaOnly(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory) {
    if (header.pixelFormat.dwRGBBitCount != 8u) {
        return NULL;
    }
    const size_t width = static_cast<size_t>(header.dwWidth);
    const size_t height = static_cast<size_t>(header.dwHeight);
    const uint64_t requiredBytes = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    if (remainingBytes < requiredBytes) {
        return NULL;
    }

    const size_t outSize = width * height * 4u;
    std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
    if (!dst) {
        bOutOfMemory = true;
        return NULL;
    }

    std::vector<uint8_t> row(width);
    for (size_t y = 0; y < height; y++) {
        if (!ReadExact(hFile, row.data(), row.size())) {
            return NULL;
        }
        uint8_t* dstRow = dst.get() + (y * width * 4u);
        for (size_t x = 0; x < width; x++) {
            dstRow[x * 4u + 0u] = 0u;
            dstRow[x * 4u + 1u] = 0u;
            dstRow[x * 4u + 2u] = 0u;
            dstRow[x * 4u + 3u] = row[x];
        }
    }

    return dst.release();
}

uint8_t* DDSWrapper::HandlePaletteIndexed(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory) {
    const size_t width = static_cast<size_t>(header.dwWidth);
    const size_t height = static_cast<size_t>(header.dwHeight);
    const uint64_t paletteBytes = 256u * 4u;
    const uint64_t pixelBytes = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    if (remainingBytes < paletteBytes + pixelBytes) {
        return NULL;
    }

    const size_t outSize = width * height * 4u;
    std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
    if (!dst) {
        bOutOfMemory = true;
        return NULL;
    }

    uint8_t palette[256u * 4u]{};
    if (!ReadExact(hFile, palette, sizeof(palette))) {
        return NULL;
    }

    const bool hasAlpha = (header.pixelFormat.dwFlags & PF_ALPHAPIXELS) != 0u;
    std::vector<uint8_t> row(width);
    for (size_t y = 0; y < height; y++) {
        if (!ReadExact(hFile, row.data(), row.size())) {
            return NULL;
        }
        uint8_t* dstRow = dst.get() + (y * width * 4u);
        for (size_t x = 0; x < width; x++) {
            size_t palIdx = static_cast<size_t>(row[x]) * 4u;
            dstRow[x * 4u + 0u] = palette[palIdx + 2u];
            dstRow[x * 4u + 1u] = palette[palIdx + 1u];
            dstRow[x * 4u + 2u] = palette[palIdx + 0u];
            dstRow[x * 4u + 3u] = hasAlpha ? palette[palIdx + 3u] : 255u;
        }
    }

    return dst.release();
}

uint8_t* DDSWrapper::HandleFourCC(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory) {
    const DWORD fourCC = header.pixelFormat.dwFourCC;
    int bcnFormat = 0;
    int inChannels = 4;
    int bytesPerBlock = 16;
    bool isSigned = false;
    bool premultipliedAlpha = false;

    switch (fourCC) {
    case FOURCC_DXT1:
        bcnFormat = 1; inChannels = 4; bytesPerBlock = 8;
        break;
    case FOURCC_DXT2:
        bcnFormat = 2; inChannels = 4; bytesPerBlock = 16; premultipliedAlpha = true;
        break;
    case FOURCC_DXT3:
        bcnFormat = 2; inChannels = 4; bytesPerBlock = 16;
        break;
    case FOURCC_DXT4:
        bcnFormat = 3; inChannels = 4; bytesPerBlock = 16; premultipliedAlpha = true;
        break;
    case FOURCC_DXT5:
        bcnFormat = 3; inChannels = 4; bytesPerBlock = 16;
        break;
    case FOURCC_BC4U:
    case FOURCC_ATI1:
        bcnFormat = 4; inChannels = 1; bytesPerBlock = 8;
        break;
    case FOURCC_BC4S:
        bcnFormat = 4; inChannels = 1; bytesPerBlock = 8; isSigned = true;
        break;
    case FOURCC_BC5U:
    case FOURCC_ATI2:
        bcnFormat = 5; inChannels = 2; bytesPerBlock = 16;
        break;
    case FOURCC_BC5S:
        bcnFormat = 5; inChannels = 2; bytesPerBlock = 16; isSigned = true;
        break;
    default:
        return NULL;
    }

    return DecodeBcnSurface(hFile, header, remainingBytes, bcnFormat, inChannels, bytesPerBlock,
        isSigned, premultipliedAlpha, bOutOfMemory);
}

uint8_t* DDSWrapper::HandleDXT10(HANDLE hFile, const DDS_HEADER& header, uint64_t remainingBytes, bool& bOutOfMemory) {
    if (remainingBytes < sizeof(DDS_DXT10_HEADER)) {
        return NULL;
    }
    DDS_DXT10_HEADER h10{};
    if (!ReadExact(hFile, &h10, sizeof(h10))) {
        return NULL;
    }
    remainingBytes -= sizeof(DDS_DXT10_HEADER);

    const size_t width = static_cast<size_t>(header.dwWidth);
    const size_t height = static_cast<size_t>(header.dwHeight);
    const uint64_t outSize64 = static_cast<uint64_t>(width) * static_cast<uint64_t>(height) * 4u;

    switch (h10.dxgiFormat) {
    case DF_BC1_TYPELESS:
    case DF_BC1_UNORM:
    case DF_BC1_UNORM_SRGB:
        return DecodeBcnSurface(hFile, header, remainingBytes, 1, 4, 8, false, false, bOutOfMemory);
    case DF_BC2_TYPELESS:
    case DF_BC2_UNORM:
    case DF_BC2_UNORM_SRGB:
        return DecodeBcnSurface(hFile, header, remainingBytes, 2, 4, 16, false, false, bOutOfMemory);
    case DF_BC3_TYPELESS:
    case DF_BC3_UNORM:
    case DF_BC3_UNORM_SRGB:
        return DecodeBcnSurface(hFile, header, remainingBytes, 3, 4, 16, false, false, bOutOfMemory);
    case DF_BC4_TYPELESS:
    case DF_BC4_UNORM:
        return DecodeBcnSurface(hFile, header, remainingBytes, 4, 1, 8, false, false, bOutOfMemory);
    case DF_BC4_SNORM:
        return DecodeBcnSurface(hFile, header, remainingBytes, 4, 1, 8, true, false, bOutOfMemory);
    case DF_BC5_TYPELESS:
    case DF_BC5_UNORM:
        return DecodeBcnSurface(hFile, header, remainingBytes, 5, 2, 16, false, false, bOutOfMemory);
    case DF_BC5_SNORM:
        return DecodeBcnSurface(hFile, header, remainingBytes, 5, 2, 16, true, false, bOutOfMemory);
    case DF_BC6H_TYPELESS:
    case DF_BC6H_UF16:
        return DecodeBcnSurface(hFile, header, remainingBytes, 6, 3, 16, false, false, bOutOfMemory);
    case DF_BC6H_SF16:
        return DecodeBcnSurface(hFile, header, remainingBytes, 6, 3, 16, true, false, bOutOfMemory);
    case DF_BC7_TYPELESS:
    case DF_BC7_UNORM:
    case DF_BC7_UNORM_SRGB:
        return DecodeBcnSurface(hFile, header, remainingBytes, 7, 4, 16, false, false, bOutOfMemory);
    case DF_R8G8B8A8_TYPELESS:
    case DF_R8G8B8A8_UNORM:
    case DF_R8G8B8A8_UNORM_SRGB: {
        if (remainingBytes < outSize64) {
            return NULL;
        }
        const size_t outSize = static_cast<size_t>(outSize64);
        std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
        if (!dst) {
            bOutOfMemory = true;
            return NULL;
        }
        if (!ReadExact(hFile, dst.get(), outSize)) {
            return NULL;
        }
        for (size_t i = 0; i < outSize; i += 4u) {
            uint8_t tmp = dst[i + 0u];
            dst[i + 0u] = dst[i + 2u];
            dst[i + 2u] = tmp;
        }
        return dst.release();
    }
    case DF_B8G8R8A8_TYPELESS:
    case DF_B8G8R8A8_UNORM:
    case DF_B8G8R8A8_UNORM_SRGB: {
        if (remainingBytes < outSize64) {
            return NULL;
        }
        const size_t outSize = static_cast<size_t>(outSize64);
        std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
        if (!dst) {
            bOutOfMemory = true;
            return NULL;
        }
        if (!ReadExact(hFile, dst.get(), outSize)) {
            return NULL;
        }
        return dst.release();
    }
    case DF_B8G8R8X8_TYPELESS:
    case DF_B8G8R8X8_UNORM:
    case DF_B8G8R8X8_UNORM_SRGB: {
        if (remainingBytes < outSize64) {
            return NULL;
        }
        const size_t outSize = static_cast<size_t>(outSize64);
        std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
        if (!dst) {
            bOutOfMemory = true;
            return NULL;
        }
        if (!ReadExact(hFile, dst.get(), outSize)) {
            return NULL;
        }
        for (size_t i = 0; i < outSize; i += 4u) {
            dst[i + 3u] = 255u;
        }
        return dst.release();
    }
    case DF_R8_TYPELESS:
    case DF_R8_UNORM: {
        const uint64_t requiredBytes = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
        if (remainingBytes < requiredBytes) {
            return NULL;
        }
        const size_t outSize = static_cast<size_t>(outSize64);
        std::unique_ptr<uint8_t[]> dst(new(std::nothrow) uint8_t[outSize]);
        if (!dst) {
            bOutOfMemory = true;
            return NULL;
        }
        std::vector<uint8_t> row(width);
        for (size_t y = 0; y < height; y++) {
            if (!ReadExact(hFile, row.data(), row.size())) {
                return NULL;
            }
            uint8_t* dstRow = dst.get() + (y * width * 4u);
            for (size_t x = 0; x < width; x++) {
                uint8_t v = row[x];
                dstRow[x * 4u + 0u] = v;
                dstRow[x * 4u + 1u] = v;
                dstRow[x * 4u + 2u] = v;
                dstRow[x * 4u + 3u] = 255u;
            }
        }
        return dst.release();
    }
    default:
        return NULL;
    }
}
