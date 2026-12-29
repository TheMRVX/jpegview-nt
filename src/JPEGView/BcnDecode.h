#pragma once

#include <cstddef>
#include <cstdint>

// Contains state and format parameters for BC1-BC7 block decoding.
// The caller must allocate dst with at least (size_t)xsize * (size_t)ysize * 4 bytes (BGRA).
struct DecodeState {
    int xsize;          // Image width in pixels (> 0)
    int ysize;          // Image height in pixels (> 0)
    int xoff;           // X offset (0)
    int yoff;           // Y offset (0)
    int n;              // BCn format: 1..7
    int inNumChannels;  // 1 (BC4), 2 (BC5), 3 (BC6H), 4 (BC1/BC2/BC3/BC7)
    int outNumChannels; // Always 4 (BGRA)
    int bytesPerBlock;  // 8 (BC1/BC4) or 16 (BC2/BC3/BC5/BC6H/BC7)
    bool isSigned;      // True for BC4S / BC5S / BC6H_SF16
    int x;              // Current x block position
    int y;              // Current y block position
};

// Decodes BC1-BC7 compressed blocks from src (length: bytes) into a 32bpp BGRA buffer dst.
// Returns true iff all blocks covering xsize x ysize were decoded.
bool ImagingBcnDecode(const uint8_t* src, uint8_t* dst, DecodeState* state, size_t bytes);
