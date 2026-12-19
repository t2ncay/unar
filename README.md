# UNAR — Unified Neural Audio Representation

![Format](https://img.shields.io/badge/format-binary%20container-blue)
![Alignment](https://img.shields.io/badge/alignment-16--byte-success)
![Lossless](https://img.shields.io/badge/PCM-bit--exact-brightgreen)

**UNAR (Unified Neural Audio Representation)** is a deterministic, 16-byte aligned binary container format built for both bit-exact lossless audio storage and low-overhead neural/DSP pipelines. Every chunk boundary is aligned for zero-copy memory mapping (`mmap`), SIMD-friendly access, and predictable seek performance via an optional frame index.

---

## Table of Contents

- [UNAR — Unified Neural Audio Representation](#unar--unified-neural-audio-representation)
  - [Table of Contents](#table-of-contents)
  - [Design Goals](#design-goals)
  - [Container Architecture](#container-architecture)
    - [Alignment \& Endianness](#alignment--endianness)
    - [Chunk Layout](#chunk-layout)
    - [Reference Stream Metrics](#reference-stream-metrics)
  - [Lossless WAV Reconstruction](#lossless-wav-reconstruction)
    - [Bit-Exact Verification](#bit-exact-verification)
  - [Building \& Usage](#building--usage)
  - [Roadmap](#roadmap)
  - [License](#license)

---

## Design Goals

- **Unified Representation:** Co-locate raw uncompressed reference audio (`PCMA`) with stream metadata (`META`), seek tables (`INDX`), and future neural/latent chunks inside a single self-describing container.
- **Deterministic Memory Layout:** Strict 16-byte chunk alignment enables direct `mmap` loading without heap reallocation or unaligned memory faults.
- **Bit-Exact Fidelity:** Raw uncompressed sample storage ensures lossless round-trips between source `.wav` files and `.unar` containers.
- **Extensible Chunk Model:** FourCC-tagged chunk architecture allows new codecs, quantized neural tokens, or feature maps to be introduced without breaking existing readers.

---

## Container Architecture

### Alignment & Endianness

- All multi-byte integer fields are stored in **little-endian** byte order.
- Every chunk starts on a **16-byte boundary** (`offset % 16 == 0`).
- Payloads whose byte length is not a multiple of 16 are zero-padded to the next 16-byte boundary; logical length calculations (e.g., exact WAV reconstruction) **must** use the frame count and channel layout declared in `META`, not the padded chunk size.

### Chunk Layout

```text
+-------------------------------------------------------------------+
| File Header (0x00 - 0x1F)                                         |
+-------------------------------------------------------------------+
| META Chunk  (0x20)          Stream format & frame count metadata  |
+-------------------------------------------------------------------+
| PCMA Chunk  (0x50)          Raw PCM payload (16-byte padded)      |
+-------------------------------------------------------------------+
| INDX Chunk  (0x02929D60)    Frame / byte-offset seek index        |
+-------------------------------------------------------------------+
```

| Chunk ID | Example Offset | Purpose                                                                                                  |
| -------- | -------------- | -------------------------------------------------------------------------------------------------------- |
| `META`   | `0x20`         | Stream descriptor: sample rate, channel count, source bit depth, total frame count.                      |
| `PCMA`   | `0x50`         | Uncompressed PCM audio payload (32-bit slots containing 24-bit source samples), zero-padded to 16 bytes. |
| `INDX`   | `0x02929D60`   | Seek/index table for random-access frame lookup without scanning the payload.                            |

### Reference Stream Metrics

Verified against a reference stereo 24-bit / 44.1 kHz stream:

| Property                   | Value                                                    |
| -------------------------- | -------------------------------------------------------- |
| **Sample Rate**            | `44,100 Hz`                                              |
| **Channels**               | `2` (Stereo)                                             |
| **Source Bit Depth**       | `24-bit` (packed into 32-bit slots in `PCMA`)            |
| **Total Frames**           | `5,395,359`                                              |
| **Exact PCM Data Size**    | `43,162,872` bytes (`5,395,359 × 2 ch × 4 bytes`)        |
| **Aligned `PCMA` Payload** | `43,162,880` bytes (padded +8 bytes to 16-byte boundary) |

---

## Lossless WAV Reconstruction

Because `PCMA` stores uncompressed samples verbatim, reconstructing a standard RIFF/WAVE file from `.unar` is **100% lossless** (bit-for-bit identical):

1. **Standard 24-bit PCM WAV (Matches Original Size)**
   - Extract the 3 significant bytes from each 32-bit slot in `PCMA` (preserving signed little-endian order).
   - Write a 44-byte RIFF/WAVE header with:
   - `AudioFormat = 1` (PCM)
   - `BitsPerSample = 24`
   - `BlockAlign = 6` (`2 ch × 3 bytes`)
   - `ByteRate = 264,600` (`44100 × 6`)

   - **Data size:** `32,372,154` bytes (`32,372,198` bytes total with header).

2. **32-bit Integer PCM WAV (Zero Bit-Shifting)**

- Copy the first `43,162,872` bytes from `PCMA` (excluding trailing 16-byte alignment padding).
- Write a 44-byte RIFF/WAVE header with:
- `AudioFormat = 1` (PCM)
- `BitsPerSample = 32`
- `BlockAlign = 8` (`2 ch × 4 bytes`)
- `ByteRate = 352,800` (`44100 × 8`)

### Bit-Exact Verification

Confirm that the decoded PCM stream of the reconstructed WAV matches the original source bit-for-bit using `ffmpeg`:

```bash
ffmpeg -i original.wav -f hash -hash md5 -
ffmpeg -i rebuilt.wav  -f hash -hash md5 -

```

Identical MD5 hashes guarantee a lossless round-trip.

---

## Building & Usage

> _Update commands below to match your build system and binary name._

```bash
# Example build (C++23 / GCC or Clang)
g++ -std=c++23 -O3 -Wall -Wextra src/*.cpp -o unar

# Encode WAV -> UNAR
./unar encode input.wav output.unar

# Decode UNAR -> WAV (lossless 24-bit PCM)
./unar decode output.unar rebuilt.wav

# Inspect chunk offsets and metadata
./unar inspect output.unar

```

---

## Roadmap

- [x] Binary container specification with 16-byte aligned chunks (`META`, `PCMA`, `INDX`)
- [ ] Lossless `unar` → `.wav` CLI extractor
- [ ] Streaming decoder & `mmap`-backed playback engine
- [ ] Neural representation / latent token chunk types alongside `PCMA`
- [ ] Formal chunk checksum validation

---

## License

MIT
