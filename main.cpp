#include "unar/unar_io.hpp"
#include "unar/unar_types.hpp"
#include "unar/wav.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string fourcc_to_string(uint32_t id) {
    char s[5]{
        static_cast<char>(id & 0xFF),
        static_cast<char>((id >> 8) & 0xFF),
        static_cast<char>((id >> 16) & 0xFF),
        static_cast<char>((id >> 24) & 0xFF),
        '\0'
    };
    return std::string(s);
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void print_usage() {
    std::cout
        << "UNAR — Unified Neural Audio Representation CLI (v0.1)\n\n"
        << "Usage:\n"
        << "  unar <input.wav> [-o output.unar]       Convert WAV -> UNAR\n"
        << "  unar <input.unar> [-o output.wav]       Convert UNAR -> WAV\n"
        << "  unar --wav <input.unar> [-o out.wav]    Force export UNAR -> WAV\n"
        << "  unar --inspect <input.unar>             Dump headers, chunks & offsets\n"
        << "  unar --help                             Show this message\n";
}

int cmd_wav_to_unar(const fs::path& in_path, const fs::path& out_path) {
    unar::WavData wav;
    std::string err;
    if (!unar::read_wav(in_path, wav, err)) {
        std::cerr << "[error] " << err << '\n';
        return 1;
    }

    unar::UnarWriter writer;

    // 1. META chunk
    unar::MetaFixedHeader meta{};
    meta.sample_rate   = wav.sample_rate;
    meta.channels      = wav.channels;
    meta.bit_depth     = wav.bit_depth;
    meta.total_frames  = wav.num_frames;
    meta.bpm           = 0.0f;
    meta.key_signature = 0;

    writer.add_chunk(
        unar::tag::META,
        std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&meta), sizeof(meta)),
        /*schema_ver=*/1
    );

    // 2. PCMA chunk (planar float32)
    unar::PcmaHeader pcma_hdr{};
    pcma_hdr.encoding = 3; // float32
    pcma_hdr.layout   = 1; // planar

    const size_t sample_bytes = wav.samples.size() * sizeof(float);
    std::vector<uint8_t> pcma_payload(sizeof(unar::PcmaHeader) + sample_bytes);
    std::memcpy(pcma_payload.data(), &pcma_hdr, sizeof(unar::PcmaHeader));
    if (sample_bytes > 0) {
        std::memcpy(pcma_payload.data() + sizeof(unar::PcmaHeader),
                    wav.samples.data(), sample_bytes);
    }

    writer.add_chunk(unar::tag::PCMA, pcma_payload, /*schema_ver=*/1);

    // Write file with 16-byte alignment + INDX footer
    if (!writer.write_to_file(out_path, /*include_index=*/true, err)) {
        std::cerr << "[error] " << err << '\n';
        return 1;
    }

    std::cout << "[ok] " << in_path.string() << " -> " << out_path.string()
              << " (" << wav.sample_rate << " Hz, "
              << wav.channels << " ch, "
              << wav.num_frames << " frames, planar float32)\n";
    return 0;
}

int cmd_unar_to_wav(const fs::path& in_path, const fs::path& out_path) {
    unar::UnarReader reader;
    std::string err;
    if (!reader.open(in_path, err)) {
        std::cerr << "[error] " << err << '\n';
        return 1;
    }

    const auto* meta_chunk = reader.find_chunk(unar::tag::META);
    const auto* pcma_chunk = reader.find_chunk(unar::tag::PCMA);
    if (!meta_chunk || !pcma_chunk) {
        std::cerr << "[error] Missing required META or PCMA chunk\n";
        return 1;
    }

    if (meta_chunk->payload.size() < sizeof(unar::MetaFixedHeader) ||
        pcma_chunk->payload.size() < sizeof(unar::PcmaHeader)) {
        std::cerr << "[error] Corrupted META or PCMA header size\n";
        return 1;
    }

    unar::MetaFixedHeader meta{};
    std::memcpy(&meta, meta_chunk->payload.data(), sizeof(meta));

    unar::PcmaHeader pcma_hdr{};
    std::memcpy(&pcma_hdr, pcma_chunk->payload.data(), sizeof(pcma_hdr));

    if (pcma_hdr.encoding != 3 || pcma_hdr.layout != 1) {
        std::cerr << "[error] Only planar float32 PCMA is supported in v0.1 export\n";
        return 1;
    }

    const size_t data_bytes = pcma_chunk->payload.size() - sizeof(unar::PcmaHeader);
    const size_t expected_samples = static_cast<size_t>(meta.channels) * static_cast<size_t>(meta.total_frames);
    if (data_bytes < expected_samples * sizeof(float)) {
        std::cerr << "[error] Truncated PCMA sample payload\n";
        return 1;
    }

    unar::WavData wav;
    wav.sample_rate = meta.sample_rate;
    wav.channels    = meta.channels;
    wav.bit_depth   = (meta.bit_depth == 16 || meta.bit_depth == 24 || meta.bit_depth == 32)
                          ? meta.bit_depth
                          : 32;
    wav.num_frames  = meta.total_frames;
    wav.samples.resize(expected_samples);
    std::memcpy(wav.samples.data(),
                pcma_chunk->payload.data() + sizeof(unar::PcmaHeader),
                expected_samples * sizeof(float));

    if (!unar::write_wav(out_path, wav, err)) {
        std::cerr << "[error] " << err << '\n';
        return 1;
    }

    std::cout << "[ok] " << in_path.string() << " -> " << out_path.string()
              << " (" << wav.sample_rate << " Hz, "
              << wav.channels << " ch, "
              << wav.bit_depth << "-bit)\n";
    return 0;
}

int cmd_inspect(const fs::path& in_path) {
    unar::UnarReader reader;
    std::string err;
    if (!reader.open(in_path, err)) {
        std::cerr << "[error] " << err << '\n';
        return 1;
    }

    const auto& h = reader.header();
    std::cout << "=== UNAR Inspect: " << in_path.string() << " ===\n"
              << "  Version      : " << h.version_major << "." << h.version_minor << "\n"
              << "  Flags        : 0x" << std::hex << h.flags << std::dec << "\n"
              << "  Chunk count  : " << h.chunk_count << "\n"
              << "  File size    : " << h.total_file_size << " bytes\n"
              << "  Index offset : 0x" << std::hex << h.index_offset << std::dec << "\n\n"
              << "  Chunks (16-byte aligned):\n";

    for (size_t i = 0; i < reader.chunks().size(); ++i) {
        const auto& c = reader.chunks()[i];
        std::cout << "    [" << i << "] " << fourcc_to_string(c.chunk_id)
                  << "  offset=0x" << std::setw(6) << std::setfill('0') << std::hex << c.file_offset << std::dec << std::setfill(' ')
                  << "  payload=" << c.payload_size << " B"
                  << "  ver=" << c.schema_ver
                  << "  flags=0x" << std::hex << c.chunk_flags << std::dec << "\n";

        if (c.chunk_id == unar::tag::META && c.payload.size() >= sizeof(unar::MetaFixedHeader)) {
            unar::MetaFixedHeader m{};
            std::memcpy(&m, c.payload.data(), sizeof(m));
            std::cout << "          -> " << m.sample_rate << " Hz, "
                      << m.channels << " ch, "
                      << m.bit_depth << "-bit src, "
                      << m.total_frames << " frames\n";
        }
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    bool force_wav = false;
    bool inspect   = false;
    std::string input_arg;
    std::string output_arg;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage();
            return 0;
        } else if (arg == "--wav") {
            force_wav = true;
        } else if (arg == "--inspect" || arg == "-i") {
            inspect = true;
        } else if (arg == "-o" && i + 1 < argc) {
            output_arg = argv[++i];
        } else if (input_arg.empty()) {
            input_arg = arg;
        } else if (output_arg.empty()) {
            output_arg = arg;
        }
    }

    if (input_arg.empty()) {
        std::cerr << "[error] Missing input file\n";
        return 1;
    }

    fs::path in_path(input_arg);
    if (inspect) {
        return cmd_inspect(in_path);
    }

    const std::string ext = to_lower(in_path.extension().string());

    if (force_wav || ext == ".unar") {
        fs::path out_path = output_arg.empty() ? in_path.parent_path() / (in_path.stem().string() + ".wav")
                                               : fs::path(output_arg);
        return cmd_unar_to_wav(in_path, out_path);
    } else if (ext == ".wav") {
        fs::path out_path = output_arg.empty() ? in_path.parent_path() / (in_path.stem().string() + ".unar")
                                               : fs::path(output_arg);
        return cmd_wav_to_unar(in_path, out_path);
    }

    std::cerr << "[error] Unrecognized file extension '" << ext << "'. Expected .wav or .unar.\n";
    return 1;
}