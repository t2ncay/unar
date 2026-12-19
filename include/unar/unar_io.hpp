#pragma once

#include "unar/unar_types.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace unar {

// In-memory representation of a single chunk for writing
struct RawChunk {
    uint32_t chunk_id     = 0;
    uint16_t schema_ver   = 1;
    uint16_t chunk_flags  = 0;
    std::vector<uint8_t> payload;
};

// Lightweight view of a parsed chunk inside a loaded UNAR file
struct ChunkView {
    uint32_t chunk_id     = 0;
    uint16_t schema_ver   = 1;
    uint16_t chunk_flags  = 0;
    uint64_t file_offset  = 0; // offset of ChunkHeader
    uint64_t payload_size = 0;
    std::span<const uint8_t> payload;
};

// Sequential TLV writer with 16-byte alignment padding and optional INDX footer
class UnarWriter {
public:
    void add_chunk(uint32_t chunk_id,
                   std::span<const uint8_t> payload,
                   uint16_t schema_ver = 1,
                   uint16_t chunk_flags = 0);

    bool write_to_file(const std::filesystem::path& path,
                       bool include_index,
                       std::string& err_msg) const;

private:
    std::vector<RawChunk> chunks_;
};

// Bounds-checked, skip-safe reader with O(1) INDX lookup when present
class UnarReader {
public:
    bool open(const std::filesystem::path& path, std::string& err_msg);

    const UnarHeader& header() const noexcept { return header_; }
    const std::vector<ChunkView>& chunks() const noexcept { return chunks_; }

    // Returns the first chunk matching chunk_id, or nullptr if absent
    const ChunkView* find_chunk(uint32_t chunk_id) const noexcept;

    // Convenience: returns file byte size
    uint64_t file_size() const noexcept { return buffer_.size(); }

private:
    std::vector<uint8_t> buffer_;
    UnarHeader header_{};
    std::vector<ChunkView> chunks_;
};

} // namespace unar