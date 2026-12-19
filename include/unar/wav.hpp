#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace unar {

struct WavData {
    uint32_t sample_rate = 0;
    uint16_t channels    = 0;
    uint16_t bit_depth   = 0;   // source bit depth: 16, 24, or 32
    uint16_t audio_fmt   = 1;   // 1 = PCM, 3 = IEEE float
    uint64_t num_frames  = 0;

    // Planar layout: size == channels * num_frames
    // Channel c, frame f -> samples[c * num_frames + f]
    std::vector<float> samples;
};

// Reads a RIFF/WAVE file into planar float32 samples [-1.0, 1.0].
// Returns true on success; populates err_msg on failure.
bool read_wav(const std::filesystem::path& path, WavData& out, std::string& err_msg);

// Writes planar float32 samples to a standard RIFF/WAVE file.
// Supports bit_depth = 16 (PCM), 24 (PCM), or 32 (IEEE float).
bool write_wav(const std::filesystem::path& path, const WavData& data, std::string& err_msg);

} // namespace unar