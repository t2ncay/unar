#include "unar/wav.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace unar {

namespace {

template <typename T>
bool read_le(std::istream& in, T& out) {
    return static_cast<bool>(in.read(reinterpret_cast<char*>(&out), sizeof(T)));
}

template <typename T>
bool write_le(std::ostream& out, T val) {
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(&val), sizeof(T)));
}

inline int32_t sign_extend_24(uint32_t v) {
    return (v & 0x00800000u) ? static_cast<int32_t>(v | 0xFF000000u) : static_cast<int32_t>(v);
}

inline float clamp_unit(float x) {
    return std::clamp(x, -1.0f, 1.0f);
}

} // namespace

bool read_wav(const std::filesystem::path& path, WavData& out, std::string& err_msg) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err_msg = "Failed to open WAV file: " + path.string();
        return false;
    }

    char riff[4]{};
    uint32_t riff_size = 0;
    char wave[4]{};
    if (!in.read(riff, 4) || !read_le(in, riff_size) || !in.read(wave, 4)) {
        err_msg = "Truncated RIFF/WAVE header";
        return false;
    }
    if (std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(wave, "WAVE", 4) != 0) {
        err_msg = "Not a valid RIFF/WAVE file";
        return false;
    }

    bool found_fmt  = false;
    bool found_data = false;

    uint16_t audio_fmt   = 0;
    uint16_t channels    = 0;
    uint32_t sample_rate = 0;
    uint16_t bit_depth   = 0;
    std::vector<uint8_t> raw_data;

    while (in) {
        char chunk_id[4]{};
        uint32_t chunk_size = 0;
        if (!in.read(chunk_id, 4) || !read_le(in, chunk_size)) {
            break;
        }

        if (std::memcmp(chunk_id, "fmt ", 4) == 0) {
            if (chunk_size < 16) {
                err_msg = "Invalid fmt chunk size";
                return false;
            }
            uint32_t byte_rate   = 0;
            uint16_t block_align = 0;
            read_le(in, audio_fmt);
            read_le(in, channels);
            read_le(in, sample_rate);
            read_le(in, byte_rate);
            read_le(in, block_align);
            read_le(in, bit_depth);

            if (chunk_size > 16) {
                in.seekg(static_cast<std::streamoff>(chunk_size - 16), std::ios::cur);
            }
            found_fmt = true;
        } else if (std::memcmp(chunk_id, "data", 4) == 0) {
            raw_data.resize(chunk_size);
            if (!in.read(reinterpret_cast<char*>(raw_data.data()), chunk_size)) {
                err_msg = "Truncated WAV data chunk";
                return false;
            }
            found_data = true;
        } else {
            // Skip unknown chunks (LIST, JUNK, bwf, etc.)
            in.seekg(static_cast<std::streamoff>(chunk_size), std::ios::cur);
        }

        // RIFF chunks are padded to an even byte boundary
        if (chunk_size & 1u) {
            in.seekg(1, std::ios::cur);
        }
    }

    if (!found_fmt || !found_data) {
        err_msg = "Missing fmt or data chunk in WAV file";
        return false;
    }
    if (channels == 0 || sample_rate == 0) {
        err_msg = "Invalid channels or sample rate in WAV file";
        return false;
    }

    const size_t bytes_per_sample = bit_depth / 8;
    const size_t frame_size       = bytes_per_sample * channels;
    if (frame_size == 0 || (audio_fmt != 1 && audio_fmt != 3)) {
        err_msg = "Unsupported WAV format (only PCM 16/24-bit and IEEE float32 supported)";
        return false;
    }

    const uint64_t num_frames = raw_data.size() / frame_size;

    out.sample_rate = sample_rate;
    out.channels    = channels;
    out.bit_depth   = bit_depth;
    out.audio_fmt   = audio_fmt;
    out.num_frames  = num_frames;
    out.samples.assign(static_cast<size_t>(channels) * static_cast<size_t>(num_frames), 0.0f);

    const uint8_t* ptr = raw_data.data();

    for (uint64_t f = 0; f < num_frames; ++f) {
        for (uint16_t c = 0; c < channels; ++c) {
            float sample = 0.0f;

            if (audio_fmt == 1 && bit_depth == 16) {
                int16_t s = 0;
                std::memcpy(&s, ptr, 2);
                sample = static_cast<float>(s) / 32768.0f;
            } else if (audio_fmt == 1 && bit_depth == 24) {
                uint32_t u = static_cast<uint32_t>(ptr[0]) |
                             (static_cast<uint32_t>(ptr[1]) << 8) |
                             (static_cast<uint32_t>(ptr[2]) << 16);
                sample = static_cast<float>(sign_extend_24(u)) / 8388608.0f;
            } else if (audio_fmt == 3 && bit_depth == 32) {
                std::memcpy(&sample, ptr, 4);
            } else {
                err_msg = "Unsupported bit depth: " + std::to_string(bit_depth);
                return false;
            }

            out.samples[static_cast<size_t>(c) * static_cast<size_t>(num_frames) + f] = sample;
            ptr += bytes_per_sample;
        }
    }

    return true;
}

bool write_wav(const std::filesystem::path& path, const WavData& data, std::string& err_msg) {
    if (data.channels == 0 || data.sample_rate == 0) {
        err_msg = "Invalid WavData (zero channels or sample rate)";
        return false;
    }

    const uint16_t out_fmt = (data.bit_depth == 32) ? 3 : 1; // 32-bit -> IEEE float
    const uint16_t out_bps = (data.bit_depth == 16 || data.bit_depth == 24 || data.bit_depth == 32)
                                 ? data.bit_depth
                                 : 32;
    const uint16_t bytes_per_sample = out_bps / 8;
    const uint16_t block_align      = static_cast<uint16_t>(data.channels * bytes_per_sample);
    const uint32_t byte_rate        = data.sample_rate * block_align;
    const uint32_t data_size        = static_cast<uint32_t>(data.num_frames * block_align);
    const uint32_t riff_size        = 36 + data_size;

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        err_msg = "Failed to open output WAV file: " + path.string();
        return false;
    }

    // RIFF header
    out.write("RIFF", 4);
    write_le(out, riff_size);
    out.write("WAVE", 4);

    // fmt chunk
    out.write("fmt ", 4);
    write_le(out, static_cast<uint32_t>(16));
    write_le(out, out_fmt);
    write_le(out, data.channels);
    write_le(out, data.sample_rate);
    write_le(out, byte_rate);
    write_le(out, block_align);
    write_le(out, out_bps);

    // data chunk
    out.write("data", 4);
    write_le(out, data_size);

    for (uint64_t f = 0; f < data.num_frames; ++f) {
        for (uint16_t c = 0; c < data.channels; ++c) {
            const float s = data.samples[static_cast<size_t>(c) * static_cast<size_t>(data.num_frames) + f];

            if (out_fmt == 1 && out_bps == 16) {
                const int16_t v = static_cast<int16_t>(std::lrint(clamp_unit(s) * 32767.0f));
                write_le(out, v);
            } else if (out_fmt == 1 && out_bps == 24) {
                const int32_t v = static_cast<int32_t>(std::lrint(clamp_unit(s) * 8388607.0f));
                uint8_t b[3] = {
                    static_cast<uint8_t>(v & 0xFF),
                    static_cast<uint8_t>((v >> 8) & 0xFF),
                    static_cast<uint8_t>((v >> 16) & 0xFF)
                };
                out.write(reinterpret_cast<const char*>(b), 3);
            } else {
                write_le(out, s);
            }
        }
    }

    if (!out) {
        err_msg = "Write error while saving WAV file";
        return false;
    }

    return true;
}

} // namespace unar