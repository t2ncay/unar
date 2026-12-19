# UNAR FXCH Effect & Parameter Registry (v0.1)

Every node inside an `FXCH` chunk carries an `effect_id` (`uint32_t`), `enabled` (`uint8_t`), `wet_dry_mix` (`uint8_t`, 0–255), and a list of `(uint16_t param_id, float value)` pairs.

| `effect_id` | Name                        | `param_id` Definitions                                                                                      |
| :---------- | :-------------------------- | :---------------------------------------------------------------------------------------------------------- |
| `0x0001`    | **Gain / Trim**             | `0`: `gain_db` (-60 to +24), `1`: `pan` (-1.0 to 1.0), `2`: `phase_invert` (0/1)                            |
| `0x0002`    | **Parametric EQ Band**      | `0`: `type` (0=bell, 1=low_shelf, 2=high_shelf, 3=hp, 4=lp), `1`: `freq_hz`, `2`: `gain_db`, `3`: `q`       |
| `0x0003`    | **Compressor**              | `0`: `threshold_db`, `1`: `ratio`, `2`: `attack_ms`, `3`: `release_ms`, `4`: `knee_db`, `5`: `makeup_db`    |
| `0x0004`    | **Saturation / Waveshaper** | `0`: `model` (0=tanh, 1=tube, 2=tape, 3=hard_clip), `1`: `drive_db`, `2`: `tone`, `3`: `output_db`          |
| `0x0005`    | **Algorithmic Reverb**      | `0`: `decay_s`, `1`: `predelay_ms`, `2`: `damping`, `3`: `room_size`, `4`: `low_cut_hz`, `5`: `high_cut_hz` |
| `0x0006`    | **Delay**                   | `0`: `time_ms`, `1`: `feedback` (0–1), `2`: `low_cut_hz`, `3`: `high_cut_hz`, `4`: `ping_pong` (0/1)        |
| `0x0007`    | **Stereo Width / M-S**      | `0`: `width` (0.0=mono, 1.0=normal, 2.0=wide), `1`: `mid_gain_db`, `2`: `side_gain_db`                      |
| `0x0008`    | **Limiter**                 | `0`: `ceiling_db`, `1`: `release_ms`, `2`: `lookahead_ms`                                                   |
| `0x0100+`   | **Custom / Neural FX**      | Reserved for research models & custom DSP nodes                                                             |
