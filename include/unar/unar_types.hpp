#pragma once

#include <cstddef>
#include <cstdint>

namespace unar {

// 4-byte ASCII tag -> uint32_t (little-endian)
constexpr uint32_t fourcc(const char (&s)[5]) noexcept {
    return static_cast<uint32_t>(static_cast<uint8_t>(s[0])) |
           (static_cast<uint32_t>(static_cast<uint8_t>(s[1])) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(s[2])) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(s[3])) << 24);
}

// Standard FourCC tags
namespace tag {
    inline constexpr uint32_t MAGIC = fourcc("UNAR");
    inline constexpr uint32_t META  = fourcc("META");
    inline constexpr uint32_t PCMA  = fourcc("PCMA");
    inline constexpr uint32_t SPEC  = fourcc("SPEC");
    inline constexpr uint32_t FXCH  = fourcc("FXCH");
    inline constexpr uint32_t NLAT  = fourcc("NLAT");
    inline constexpr uint32_t INDX  = fourcc("INDX");
    inline constexpr uint32_t CSUM  = fourcc("CSUM");
}

// 16-byte alignment for SIMD/AVX zero-copy mmap
inline constexpr std::size_t CHUNK_ALIGNMENT = 16;

constexpr std::size_t align_up(std::size_t value, std::size_t alignment = CHUNK_ALIGNMENT) noexcept {
    return (value + alignment - 1) & ~(alignment - 1);
}

#pragma pack(push, 1)

// 32-byte Global Header
struct UnarHeader {
    uint32_t magic;            // "UNAR" (0x52414E55 LE)
    uint16_t version_major;    // 1
    uint16_t version_minor;    // 0
    uint32_t flags;            // bit 0 = has INDX
    uint32_t chunk_count;      // total chunks in file
    uint64_t total_file_size;  // sanity check for truncation
    uint64_t index_offset;     // byte offset to INDX (0 if absent)
};
static_assert(sizeof(UnarHeader) == 32, "UnarHeader must be exactly 32 bytes");

// 16-byte Universal Chunk Header
struct ChunkHeader {
    uint32_t chunk_id;         // FourCC tag
    uint16_t schema_ver;       // payload schema version
    uint16_t chunk_flags;      // bit 0 = compressed, bit 1 = optional
    uint64_t payload_size;     // exact payload bytes (excl. header & padding)
};
static_assert(sizeof(ChunkHeader) == 16, "ChunkHeader must be exactly 16 bytes");

// META fixed prefix (followed by optional UTF-8 key-value tail)
struct MetaFixedHeader {
    uint32_t sample_rate;      // e.g., 48000
    uint16_t channels;         // 1 = mono, 2 = stereo
    uint16_t bit_depth;        // 16, 24, 32
    uint64_t total_frames;     // sample frames per channel
    float    bpm;              // 0.0f if unknown
    uint8_t  key_signature;    // 0 if unknown
    uint8_t  reserved[3];      // pad to 24 bytes
};
static_assert(sizeof(MetaFixedHeader) == 24, "MetaFixedHeader must be exactly 24 bytes");

// PCMA header (followed immediately by raw sample bytes)
struct PcmaHeader {
    uint8_t encoding;          // 1 = int16, 2 = int24, 3 = float32, 4 = float64
    uint8_t layout;            // 0 = interleaved, 1 = planar
    uint8_t reserved[6];       // pad to 8 bytes
};
static_assert(sizeof(PcmaHeader) == 8, "PcmaHeader must be exactly 8 bytes");

// INDX entry (16 bytes each)
struct IndexEntry {
    uint32_t chunk_id;         // FourCC tag
    uint32_t reserved;
    uint64_t file_offset;      // byte offset to ChunkHeader
};
static_assert(sizeof(IndexEntry) == 16, "IndexEntry must be exactly 16 bytes");

#pragma pack(pop)

} // namespace unar