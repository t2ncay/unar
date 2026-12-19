# UNAR File Format Specification (v0.1)

**UNAR** (Unified Neural Audio Representation) is a zero-copy, `mmap`-ready, extensible binary container format designed for audio ML research, DSP-state serialization, and high-throughput training pipelines.

---

## 1. Design Principles

- **Byte Order:** Strictly **Little-Endian** across all fields.
- **Alignment:** Every chunk header and chunk payload begins on a **16-byte boundary** (`CHUNK_ALIGNMENT = 16`). Unused bytes between chunks are zero-padded (`0x00`). This allows direct `mmap()` casting to SIMD (SSE/AVX/NEON) and GPU buffers without unaligned loads or copies.
- **Skip-Safe Forward Compatibility:** Every chunk begins with a fixed 16-byte header containing its exact `payload_size`. Older parsers encountering an unknown FourCC tag MUST advance by `align_up(16 + payload_size, 16)` without failing.
- **No 4 GB Limit:** All chunk sizes and file offsets use unsigned 64-bit integers (`uint64_t`).

---

## 2. File Layout Overview

```text
+-------------------------------------------------------+
|  GLOBAL HEADER  (32 bytes, offset 0x00)               |
+-------------------------------------------------------+
|  CHUNK 0  [ChunkHeader (16 B) + Payload + 0-Pad]      |  <- 16-byte aligned
+-------------------------------------------------------+
|  CHUNK 1  [ChunkHeader (16 B) + Payload + 0-Pad]      |  <- 16-byte aligned
+-------------------------------------------------------+
|  ...                                                  |
+-------------------------------------------------------+
|  INDEX CHUNK  (`INDX`)  (optional, at EOF)            |  <- O(1) chunk lookup
+-------------------------------------------------------+
```

---

## 3. Global Header (32 Bytes Fixed)

Located at byte offset `0x00`.

| Offset | Size | Type       | Field             | Description                                                          |
| ------ | ---- | ---------- | ----------------- | -------------------------------------------------------------------- |
| `0x00` | 4 B  | `char[4]`  | `magic`           | File signature: `"UNAR"` (`55 4E 41 52`)                             |
| `0x04` | 2 B  | `uint16_t` | `version_major`   | Major spec version (`1`)                                             |
| `0x06` | 2 B  | `uint16_t` | `version_minor`   | Minor spec version (`0`)                                             |
| `0x08` | 4 B  | `uint32_t` | `flags`           | Bit `0`: has `INDX` chunk; Bit `1`: streaming; Bits `2–31`: reserved |
| `0x0C` | 4 B  | `uint32_t` | `chunk_count`     | Total number of chunks in file (including `INDX` if present)         |
| `0x10` | 8 B  | `uint64_t` | `total_file_size` | Total file size in bytes (truncation sanity check)                   |
| `0x18` | 8 B  | `uint64_t` | `index_offset`    | Byte offset to `INDX` chunk header (`0` if absent)                   |

---

## 4. Universal Chunk Header (16 Bytes Fixed)

Precedes every chunk payload.

| Offset | Size | Type       | Field          | Description                                                |
| ------ | ---- | ---------- | -------------- | ---------------------------------------------------------- |
| `0x00` | 4 B  | `char[4]`  | `chunk_id`     | 4-byte ASCII FourCC tag                                    |
| `0x04` | 2 B  | `uint16_t` | `schema_ver`   | Payload schema version for this chunk type                 |
| `0x06` | 2 B  | `uint16_t` | `chunk_flags`  | Bit `0`: compressed; Bit `1`: optional/ignorable           |
| `0x08` | 8 B  | `uint64_t` | `payload_size` | Exact payload size in bytes (excluding header and padding) |

**Next chunk offset formula:**

```c
next_offset = current_offset + align_up(16 + payload_size, 16);

```

---

## 5. FourCC Chunk Registry

### `META` — Core Audio Metadata (Required)

Defines the ground-truth timebase and semantic tags.

**Fixed prefix (24 bytes):**

| Offset | Size | Type         | Field           | Description                              |
| ------ | ---- | ------------ | --------------- | ---------------------------------------- |
| `0x00` | 4 B  | `uint32_t`   | `sample_rate`   | Sample rate in Hz (e.g., `48000`)        |
| `0x04` | 2 B  | `uint16_t`   | `channels`      | Channel count (`1` = mono, `2` = stereo) |
| `0x06` | 2 B  | `uint16_t`   | `bit_depth`     | Source bit depth (`16`, `24`, `32`)      |
| `0x08` | 8 B  | `uint64_t`   | `total_frames`  | Number of sample frames per channel      |
| `0x10` | 4 B  | `float`      | `bpm`           | Tempo in BPM (`0.0f` if unknown)         |
| `0x14` | 1 B  | `uint8_t`    | `key_signature` | Key code (`0` if unknown)                |
| `0x15` | 3 B  | `uint8_t[3]` | `reserved`      | Zero-filled padding                      |

**Variable tail (optional):** UTF-8 `key=value` entries separated by `\0`.

---

### `PCMA` — Raw Audio Waveform

Lossless audio samples in interleaved or planar layout.

**Header (8 bytes):**

| Offset | Size | Type         | Field      | Description                                                  |
| ------ | ---- | ------------ | ---------- | ------------------------------------------------------------ |
| `0x00` | 1 B  | `uint8_t`    | `encoding` | `1` = int16, `2` = int24, `3` = float32, `4` = float64       |
| `0x01` | 1 B  | `uint8_t`    | `layout`   | `0` = interleaved (`LRLR...`), `1` = planar (`LLL...RRR...`) |
| `0x02` | 6 B  | `uint8_t[6]` | `reserved` | Zero-filled padding                                          |

Followed immediately by raw sample bytes (`total_frames * channels * sample_bytes`).

---

### `SPEC` — Precomputed Spectral Representation (Optional)

Caches STFT or Mel-spectrogram tensors to avoid recomputation during training.

- `uint32_t fft_size` (e.g., `1024`, `2048`)
- `uint32_t hop_size` (e.g., `256`, `512`)
- `uint16_t window_type` (`0` = Hann, `1` = Hamming, `2` = Blackman)
- `uint16_t spec_type` (`0` = Complex STFT, `1` = Magnitude, `2` = Log-Mel)
- `uint32_t n_bins`
- `uint32_t n_frames`
- `float[] data`

---

### `FXCH` — Effect / DSP Chain (Optional)

Stores an ordered graph of DSP nodes and parameter states. See [`effect_table.md`](https://www.google.com/search?q=effect_table.md) for standardized `effect_id` and `param_id` values.

- `uint16_t node_count`
- `uint16_t flags` (`0` = parameters only, `1` = dry `PCMA` + wet state)
- `node_count` sequential node records:
- `uint32_t effect_id`
- `uint8_t enabled` (`0` or `1`)
- `uint8_t wet_dry_mix` (`0–255`)
- `uint16_t param_count`
- `param_count` pairs of `(uint16_t param_id, float value)`

---

### `NLAT` — Neural Latent Representation (Optional)

Stores codec tokens (RVQ), autoencoder latents, or conditioning embeddings.

- `uint32_t model_id_hash`
- `uint8_t dtype` (`0` = float32, `1` = float16, `2` = bfloat16, `3` = int32 RVQ tokens)
- `uint8_t rank`
- `uint16_t reserved`
- `uint64_t shape[rank]`
- `uint8_t[] tensor_data`

---

### `INDX` — Footer Index Table (Optional)

Provides $O(1)$ random access to chunks without linear scanning. Consists of `N` fixed 16-byte entries:

| Offset | Size | Type       | Field         | Description                                   |
| ------ | ---- | ---------- | ------------- | --------------------------------------------- |
| `0x00` | 4 B  | `uint32_t` | `chunk_id`    | FourCC tag of indexed chunk                   |
| `0x04` | 4 B  | `uint32_t` | `reserved`    | Zero-filled                                   |
| `0x08` | 8 B  | `uint64_t` | `file_offset` | Absolute byte offset to chunk's `ChunkHeader` |

---

### `CSUM` — Integrity Checksum (Optional)

Stores a CRC32 or xxHash64 over preceding file bytes to catch corrupted dataset shards before training.
