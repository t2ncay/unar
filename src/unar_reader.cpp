#include "unar/unar_io.hpp"

#include <cstring>
#include <fstream>

namespace unar {

bool UnarReader::open(const std::filesystem::path& path, std::string& err_msg) {
    chunks_.clear();
    buffer_.clear();

    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        err_msg = "Failed to open UNAR file: " + path.string();
        return false;
    }

    const std::streamsize size = in.tellg();
    if (size < static_cast<std::streamsize>(sizeof(UnarHeader))) {
        err_msg = "File is smaller than UNAR global header (32 bytes)";
        return false;
    }

    buffer_.resize(static_cast<size_t>(size));
    in.seekg(0, std::ios::beg);
    if (!in.read(reinterpret_cast<char*>(buffer_.data()), size)) {
        err_msg = "Failed to read UNAR file into memory";
        return false;
    }

    std::memcpy(&header_, buffer_.data(), sizeof(UnarHeader));

    if (header_.magic != tag::MAGIC) {
        err_msg = "Invalid UNAR magic signature";
        return false;
    }

    if (header_.total_file_size > buffer_.size()) {
        err_msg = "Truncated UNAR file (header size exceeds actual file size)";
        return false;
    }

    // Skip-safe linear scan across all chunks
    uint64_t offset = sizeof(UnarHeader);
    const uint64_t limit = buffer_.size();

    while (offset + sizeof(ChunkHeader) <= limit) {
        ChunkHeader ch{};
        std::memcpy(&ch, buffer_.data() + offset, sizeof(ChunkHeader));

        const uint64_t payload_start = offset + sizeof(ChunkHeader);
        if (payload_start + ch.payload_size > limit) {
            err_msg = "Truncated chunk payload at offset " + std::to_string(offset);
            return false;
        }

        chunks_.push_back(ChunkView{
            .chunk_id     = ch.chunk_id,
            .schema_ver   = ch.schema_ver,
            .chunk_flags  = ch.chunk_flags,
            .file_offset  = offset,
            .payload_size = ch.payload_size,
            .payload      = std::span<const uint8_t>(buffer_.data() + payload_start, ch.payload_size),
        });

        const uint64_t step = align_up(sizeof(ChunkHeader) + ch.payload_size, CHUNK_ALIGNMENT);
        offset += step;
    }

    return true;
}

const ChunkView* UnarReader::find_chunk(uint32_t chunk_id) const noexcept {
    for (const auto& c : chunks_) {
        if (c.chunk_id == chunk_id) {
            return &c;
        }
    }
    return nullptr;
}

} // namespace unar