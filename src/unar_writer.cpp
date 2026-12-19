#include "unar/unar_io.hpp"

#include <cstring>
#include <fstream>

namespace unar {

void UnarWriter::add_chunk(uint32_t chunk_id,
                           std::span<const uint8_t> payload,
                           uint16_t schema_ver,
                           uint16_t chunk_flags) {
    RawChunk chunk;
    chunk.chunk_id    = chunk_id;
    chunk.schema_ver  = schema_ver;
    chunk.chunk_flags = chunk_flags;
    chunk.payload.assign(payload.begin(), payload.end());
    chunks_.push_back(std::move(chunk));
}

bool UnarWriter::write_to_file(const std::filesystem::path& path,
                               bool include_index,
                               std::string& err_msg) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        err_msg = "Failed to open output UNAR file: " + path.string();
        return false;
    }

    // Reserve space for the 32-byte global header (patched at the end)
    UnarHeader header{};
    header.magic         = tag::MAGIC;
    header.version_major = 1;
    header.version_minor = 0;
    header.flags         = include_index ? 1u : 0u;
    header.chunk_count   = static_cast<uint32_t>(chunks_.size() + (include_index ? 1 : 0));

    out.write(reinterpret_cast<const char*>(&header), sizeof(UnarHeader));

    uint64_t cursor = sizeof(UnarHeader);
    std::vector<IndexEntry> index_entries;
    if (include_index) {
        index_entries.reserve(chunks_.size());
    }

    constexpr uint8_t zero_pad[CHUNK_ALIGNMENT]{};

    for (const auto& chunk : chunks_) {
        const uint64_t chunk_offset = cursor;

        if (include_index) {
            index_entries.push_back(IndexEntry{
                .chunk_id    = chunk.chunk_id,
                .reserved    = 0,
                .file_offset = chunk_offset,
            });
        }

        ChunkHeader ch{};
        ch.chunk_id     = chunk.chunk_id;
        ch.schema_ver   = chunk.schema_ver;
        ch.chunk_flags  = chunk.chunk_flags;
        ch.payload_size = chunk.payload.size();

        out.write(reinterpret_cast<const char*>(&ch), sizeof(ChunkHeader));
        if (!chunk.payload.empty()) {
            out.write(reinterpret_cast<const char*>(chunk.payload.data()),
                      static_cast<std::streamsize>(chunk.payload.size()));
        }

        const uint64_t raw_size     = sizeof(ChunkHeader) + chunk.payload.size();
        const uint64_t aligned_size = align_up(raw_size, CHUNK_ALIGNMENT);
        const uint64_t pad_bytes    = aligned_size - raw_size;

        if (pad_bytes > 0) {
            out.write(reinterpret_cast<const char*>(zero_pad),
                      static_cast<std::streamsize>(pad_bytes));
        }

        cursor += aligned_size;
    }

    // Optional INDX footer chunk
    if (include_index) {
        header.index_offset = cursor;

        const uint64_t indx_payload_size = index_entries.size() * sizeof(IndexEntry);
        ChunkHeader indx_hdr{};
        indx_hdr.chunk_id     = tag::INDX;
        indx_hdr.schema_ver   = 1;
        indx_hdr.chunk_flags  = 0;
        indx_hdr.payload_size = indx_payload_size;

        out.write(reinterpret_cast<const char*>(&indx_hdr), sizeof(ChunkHeader));
        if (!index_entries.empty()) {
            out.write(reinterpret_cast<const char*>(index_entries.data()),
                      static_cast<std::streamsize>(indx_payload_size));
        }

        const uint64_t raw_size     = sizeof(ChunkHeader) + indx_payload_size;
        const uint64_t aligned_size = align_up(raw_size, CHUNK_ALIGNMENT);
        const uint64_t pad_bytes    = aligned_size - raw_size;

        if (pad_bytes > 0) {
            out.write(reinterpret_cast<const char*>(zero_pad),
                      static_cast<std::streamsize>(pad_bytes));
        }

        cursor += aligned_size;
    }

    header.total_file_size = cursor;

    // Seek back and write the finalized global header
    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(&header), sizeof(UnarHeader));

    if (!out) {
        err_msg = "Write error while finalizing UNAR file";
        return false;
    }

    return true;
}

} // namespace unar