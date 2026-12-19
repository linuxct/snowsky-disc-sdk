# SNOWSKY DISC firmware 2.73 vs 2.57

Firmware 2.73 runs native Linux apps from the microSD card. Opening an app stops the stock player and UI. Both restart when the app exits.

[App manifest](#app-manifest) · [Launch sequence](#launch-sequence) · [Hardware API](#hardware-api) · [Kernel](#kernel) · [Playback](#playback) · [Streaming](#streaming)

Static analysis of the two OTAs. Unless noted, addresses refer to 2.73: virtual addresses in executables, ELF offsets in libraries and offsets in the decompressed kernel.

## Firmware images

| Component | 2.57 | 2.73 |
|---|---|---|
| Main rootfs snapshot | [ba9c310](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/ba9c31044da775113190afd9ec4cfc1724a3258a) | [1eda2e1](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/1eda2e180b2697ed3a9184ac67c79c9ded631c1f) |
| Release ZIP | `SNOWSKY_DISC_update_20260909_v257.zip` | `SNOWSKY_DISC_update_20261216_v273.zip` |
| Main `rootfs.squashfs` | 80,596,992 bytes | 81,620,992 bytes |
| Tracked paths, including symlinks | 3,299 | 3,304 |
| Main `xImage` | 4,423,744 bytes, Linux 4.4.94 #236 | 4,423,744 bytes, Linux 4.4.94 #263 |
| Recovery | 18 | 18, same kernel and rootfs hashes |
| Buildroot identification | `2020.02.1-03166-ge3b468a-dirty` | `2020.02.1-03310-g338a223-dirty` |
| `/usr/bin/mq_ui` | 4,584,456 bytes | 4,682,988 bytes |
| `/usr/bin/mq_player` | 4,601,368 bytes | 4,932,120 bytes |

The rootfs diff covers 52 paths: 47 modified, 5 added, none deleted. The additions are `S22chargeanim`, `charge_anim`, `libdisc_hw.so.1`, `qplay_icon.png` and `batter_charge.png`.

## App manifest

The file browser looks for `app.json` in the current directory under `/tmp/sdcard/`. The Hello World example consists of two files: an executable named `disc-hello-world-applet` and this manifest:

```json
{
  "schema_version": 1,
  "executable": "disc-hello-world-applet"
}
```

`mq_ui` checks the filename at `0x45bd5c` and parses the manifest at `0x43515c`. Keys are case-sensitive. The file must contain one complete JSON object, 1–4,096 bytes, with no embedded NUL.

| Field | Accepted value | Default |
|---|---|---|
| `schema_version` | Number `1`, not the string `"1"` | Required |
| `executable` | Filename, 1–127 bytes, `[A-Za-z0-9._-]` only, excluding `.` and `..` | Required |
| `name` | 1–127 bytes, no CR or LF | Executable filename |
| `icon` | Filename ending in lowercase `.png` | No custom icon |
| `audio_mode` | `"self"` or `"managed"` | `"self"` |
| `power_manage` | `"y"` or `"n"` | `"y"` |
| `long_press_exit` | `"y"` or `"n"` | `"y"` |

Keep the executable and optional icon beside `app.json`. Paths must match `realpath()`, fit in 4,095 bytes and contain no CR or LF. The executable needs execute permission. Symlinks and nested executable paths fail validation (`0x434fa0`, `0x435094`).

Invalid names and icons fall back to their defaults. Invalid `audio_mode`, `power_manage` or `long_press_exit` values fail installation. The icon reader (`0x435f54`) checks the PNG signature, 13-byte `IHDR`, file size (≤256 KiB) and dimensions (1–180 pixels per side).

### Installation

`mq_ui` stores an array in `/usr/data/fiio/third_party_apps.json`. Each record contains `path`, `name`, optional `icon` and three booleans: `self_audio`, `power_manage`, `long_press_exit`. `managed` maps to `self_audio: false`.

- The absolute executable path identifies the app. Reinstalling updates that entry; a different path adds one (`0x435c6c`).
- The launcher uses the saved options. Reinstall after editing `app.json`. Uninstalling removes the entry but leaves the card files intact (`0x435de8`).
- The home screen allocates five built-in entries plus one per app (`0x433ec4`). The registry has a 1 MiB limit, not a fixed app count.
- Updates use a temporary file, `fsync` and rename (`0x434df8`, `0x435a34`). If the registry is missing, `0x4356fc` tries the older single-entry file `/usr/data/fiio/third_party_app`.

## Launch sequence

1. [`mq_ui`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/bin/mq_ui) (`0x43611c`) publishes `/run/fiio-apps/launch` using a temporary file and `link()`. The four lines are the absolute executable path, audio mode, `power_manage` and `long_press_exit`. A pending request cannot be overwritten.
2. [`fiio_init.sh`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/fiio_init.sh#L40-L192) checks the mount, directory and executable, then stops the stock UI and player by PID. It also stops `udhcpc`, `wpa_supplicant`, `curl`, `wget`, `bluetoothd`, `bluealsa` and `brcm_patchram_plus`.
3. The script changes to the app directory and starts a new [`mq_player`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/bin/mq_player) as the host. For the example above: `mq_player --app ./disc-hello-world-applet self y y`. The host (`0x52d700`) calls `execl(path, path, NULL)`. The app receives only `argv[0]`, not the host options. Relative asset paths work; the app directory is not in `LD_LIBRARY_PATH`.
4. The script feeds the watchdog. The host monitors the child with `waitid` and handles the selected services below. On exit it sends `SIGTERM` to the app's process group, then `SIGKILL` after up to one second. The child also requests `SIGKILL` if the host dies.
5. The script logs the result to `/usr/data/fiio/log/process_failed.txt` and restarts the stock pair. `FIIO_UI_STARTUP_REASON=third_party_return` skips the boot animation (`mq_ui` `0x495544`).

### Host options

- **`audio_mode: "self"`** skips audio setup. Use it for silent apps or direct DAC control.
- **`audio_mode: "managed"`** sets `FIIO_APP_AUDIO_MODE=managed` in the child. The host routes `LO3_MUX` to `LI11`, sets both DACs to rate index 2 and attenuation 72, then unmutes them. It prepares and **closes** playback PCM `hw:0,3` before launching the app: stereo, 48 kHz, S32_LE, two 1,920-frame periods. The app still has to open a stream and write samples (`0x5275b0`).
- **`power_manage: "y"`** selects USB-C sink mode, disables OTG and checks input and charging about every 330 ms. `SYSCONFIG.CHARGE_PROTECT` in `/usr/data/fiio/db/sysconfig.db` controls the 80% limit. An unreadable setting enables the limit. Runtime failures trigger a retry after 5 s (`0x524390`, `0x524100`).
- **`long_press_exit: "y"`** returns to stock on `(EV_KEY, 264, 1)` from `x2000_key`. With `"n"`, provide an exit control in the app.

Failure to initialize a requested service can prevent launch.

## Hardware API

### Target ABI

| Property | Evidence in the shipped executables and library |
|---|---|
| Processor / ABI | ELF32 **little-endian MIPS32r2**, O32, hard float, 32-bit GPRs, 64-bit FPU registers, **NaN2008** |
| Executable interpreter | `/lib/ld-linux-mipsn8.so.1` |
| Runtime | glibc 2.29, `libstdc++.so.6.0.24`, TinyALSA 1.1.1, ALSA `libasound.so.2` |
| Kernel compiler banner | Ingenic GCC 7.2.0, `xburst2(fp64)+glibc2.29`; evidence for the target, not a requirement to use that exact compiler |
| New library | [`/usr/lib/libdisc_hw.so.1`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/lib/libdisc_hw.so.1), 15,596 bytes, SONAME `libdisc_hw.so.1`, needs `libtinyalsa.so.1` and `libc.so.6` |

Use `-EL -mips32r2 -mabi=32 -mhard-float -mfp64 -mnan=2008` with a matching sysroot. Link with `-l:libdisc_hw.so.1`; there is no unversioned symlink.

[`disc_hw.h`](https://github.com/linuxct/snowsky-disc-sdk/blob/main/include/disc_hw.h) declares all 18 exports. Names are exact; C types are inferred. Unless noted, calls return 0 or a negative MIPS errno. The tables omit the `disc_hw_` prefix.

### DACs

| Export | Offset | Behavior |
|---|---|---|
| `audio_open` | `0x1b18` | Takes `/run/disc-hw-audio.lock` or returns `-EBUSY`. Powers up **unmuted** at attenuation 72/72. |
| `audio_close` | `0x1a4c` | Releases descriptors and handle. Does not explicitly mute, power off or restore the mixer. |
| `audio_set_attenuation` | `0x14ac` | Independent raw bytes 0–255 for `/dev/cs43131` and `/dev/cs43131c`. Channel order and dB scale unconfirmed. |
| `audio_set_mute` | `0x1558` | 1 mutes, 0 unmutes. |
| `audio_set_rate` | `0x1600` | Same rate list as `audio_open`. |
| `audio_set_filter` | `0x175c` | Indices 0–5 map to `00 80 c0 40 20 02` hex. |
| `audio_set_dre` | `0x18a4` | 0/1 on the primary DAC. |
| `audio_set_power` | `0x1938` | Powering back on restores cached settings but leaves the DACs muted. |

Rate indices 1–8 (`0x3338`): 44.1, 48, 88.2, 96, 176.4, 192, 352.8 and 384 kHz. Rate and filter changes mute both DACs, then restore the previous mute state on success. A failed write can leave one DAC updated and the pair muted. Controls other than power return `-EHOSTDOWN` (MIPS `-147`) while powered off.

<details>
<summary>DAC ioctl values</summary>

Helper `0x112c` uses `0x20004d30` for power-up, `0x20004d2f` for power-down and `0x20004d2d`/`0x20004d2e` for mute/unmute. Byte requests share prefix `0x80014d`: suffixes `38/3c` receive 3 then 0, `34/36` the rate index, `29/32` zero, `2d/42` and `2f/44` the two attenuation settings, `46` DRE and `3e/40` the filter.

</details>

### Display, battery and input

| Export | Offset | Behavior |
|---|---|---|
| `backlight_get`, `backlight_set` | `0x1e08`, `0x1ef0` | 0–100% via `/sys/class/backlight/backlight/{brightness,max_brightness}`. Positive settings write at least 1. |
| `screen_set` | `0x214c` | 0 blanks the backlight and turns off `/dev/lcd_st77916`. 1–100 powers on, waits 100 ms and sets brightness. |
| `touch_set_awake` | `0x20f4` | Sleeps or wakes `/dev/cst816t` independently of the panel. |
| `battery_current_raw` | `0x2088` | Signed `current_now`; scaling changed in 2.73. |
| `battery_voltage_uv`, `battery_temperature_decic` | `0x20ac`, `0x20d0` | `voltage_now` in µV and `temp` in tenths of °C. |
| `keys_open` | `0x22dc` | Returns a nonblocking fd for `x2000_key`. Close it after use. |
| `keys_read` | `0x2504` | Returns 1 for an `EV_KEY` event, `-EAGAIN` when drained, `-EIO` on EOF or a short read. Values 0/1/2 mean release/press/repeat. |
| `key_from_code` | `0x2620` | Returns a logical button ID, or 0 for an unknown code. |

Battery files live under `/sys/class/power_supply/cw221X-bat/`. Read `capacity` directly for percentage.

The library does not draw or report touch coordinates. `mq_ui` uses a 360 × 360 framebuffer at `/dev/fb0` (`0x403dbc`, `0x5792f0`). It reads stride and pixel format from the driver, flips pages and waits for vsync. In 2.73 it stops flushing if double buffering or synchronization fails. Touch events come from the `cst816t` evdev device (`0x57a020`, `0x57a1d0`).

| Logical ID | Physical button | Raw codes | Long press |
|---|---|---|---|
| 1 | Power | 259, 264, 265 | 264 |
| 2 | Play | 250, 268, 269 | 268 |
| 3 | Volume down | 252, 262, 267 | 262 |
| 4 | Volume up | 251, 263, 266 | 263 |

The mappings come from library table `0x32e0` and kernel functions `key_probe` (`0x4958b4`), `keys_long_press_timer` (`0x4950b4`) and `key_work_handler` (`0x4952dc`). Use the raw code to distinguish gestures.

## Kernel

Both [2.57](https://discpick.fiio.net/v257/main_os/ota_v257/manifest.sha256) and [2.73](https://discpick.fiio.net/v273/main_os/ota_v273/manifest.sha256) ship Linux 4.4.94. Each `xImage` contains a gzip payload at offset `0x4260` that decompresses to 10,170,640 bytes with 53,223 kernel symbols.

| Kernel routine | 2.57 → 2.73 | Consequence |
|---|---|---|
| `cs43131_ioctl` | 1,732 → 1,772 bytes between symbols; new offset `0x482b1c` | Revised bad-command, user-copy and write-result paths. The new code has explicit negative error returns including `-EFAULT`. |
| `cs43131c_ioctl` | 1,104 → 1,144 bytes; `0x483f0c` | Matching checks on the second DAC, including propagation of failed register writes in paths that previously continued. |
| `cw_get_current` | Same 204-byte span; `0x484f3c` → `0x484fe0` | Arithmetic and scaling changed substantially despite identical function length. |

The CW221x driver applies a factor `k` of 1,600 or 3,815 to a signed 16-bit reading `r`. In 2.57 it computed `(r × k / 2000) / 1000`; in 2.73 it computes `(r × k × 1000) / 2000`. With integer truncation, `r = 100` and `k = 1600` now give 80,000 instead of 0. This changes the reported current, not the physical draw.

## Charging before boot

On shutdown, `mq_player` (`0x5261b0`) writes `/usr/data/power_off_mark`. Its presence starts [`charge_anim`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/bin/charge_anim) through [`S22chargeanim`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/etc/init.d/S22chargeanim) before `S98FIIO`. A nonzero value enables the 80% charge limit. The script removes the marker when the program returns.

- At startup, the program waits 1.5 s for USB input and an ADC reading above 500. Without a charger, normal boot continues.
- During charging, it checks capacity and temperature once per second. It disables charging outside 0–55 °C or when the temperature is unavailable.
- The display follows `SCREEN_ROT`, uses the new `batter_charge.png` and blanks after 30 s. Holding the button for about 2 s resumes boot. Disconnecting the charger starts a 5 s shutdown countdown.

## Playback

### UI and USB

- **System background:** the picker accepts PNG, JPG, JPEG and BMP. `mq_player` (`0x4a2c6c`) converts the image to 360 × 360 and saves `/usr/data/fiio/system_background.png`. The adjacent `.conf` stores the custom-background flag and black overlay percentage (0–100, default 40).
- **Menus:** [11 locales](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/config/ui/set_menu) gain “Third-party app” and a USB connection prompt. English “Category” becomes “Library”.
- **USB storage:** the player refuses storage mode if the card fails to unmount (`0x524964`). USB audio now checks `/proc/asound/card%d/stream%d` rather than assuming stream 0 and cancels startup if the requested mode changes.
- **ADB:** new Chinese status messages distinguish startup, success and failure. The player adds FunctionFS and USB controller binding checks. `adbd` already shipped in 2.57.

### Library and player

| Area | Change in 2.73 |
|---|---|
| Sorting | New queries group by `COALESCE(ALBUM_ARTIST, ARTIST)` and sort by disc, track, then title or filename. Zero disc and track numbers sort last. This applies to library queries, not necessarily the file browser. |
| Scans and playlists | SQLite savepoints and rollback for scans, song batches and custom playlist edits. Path matching distinguishes CUE, ISO, M3U and track. |
| Resume | A dedicated worker waits for storage and playback ownership. Saved state now includes M3U status. The UI limits how long it waits for song metadata. |
| Metadata | A separate `--fiio-media-info` process emits `FIIO_MEDIA_INFO_V1` records (`0x46a20c`). New fields include ReplayGain track/album gain and peak, CUE text, artwork and lyric sizes. |
| Artwork | iTunes searches vary entity and limit, drop `explicit=false` and compare artist, album and title across storefronts. The code includes Traditional-to-Simplified Chinese normalization. |
| Playback | New error paths preserve progress on failed seeks, reject late gapless handoffs and stop retries when output is unavailable. Bluetooth output switching remembers whether playback was stopped. |
| EQ | Multiple preset names can be read and written together. Invalid PEQ filter types fall back to peak. |

## Decoders

FFmpeg remains at 4.2.2. The new build adds AC-3 and E-AC-3 decoders, Matroska/WebM, HLS and MPEG-TS demuxers, AAC-LATM and AC-3 parsers, the `crypto` protocol and `av_lzo1x_decode`. It has no registered video decoder or standalone AC-3 demuxer. HLS SAMPLE-AES is unsupported.

[`libfiio_decoder.so`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/lib/libfiio_decoder.so) grows from 50,788 to 67,408 bytes and adds five network functions. The stock player does not directly import them.

| Entry | ELF value | Recovered role |
|---|---|---|
| `FiioNetworkOpen` | `0xb4b4` | Eight handle slots, HTTP(S) input, best audio stream selection and decoder setup. |
| `FiioNetworkRead` | `0xbf80` | Packet/frame decoding and conversion to signed 32-bit stereo PCM. |
| `FiioNetworkSeek` | `0xc910` | Conditional seeking, including FLAC STREAMINFO and packet-position logic. |
| `FiioNetworkGetMetadata` | `0xd4a8` | Title, artist, album, codec and bitrate lookup. |
| `FiioNetworkClose` | `0xd778` | Release the handle and associated decoder state. |

`FiioNetworkOpen` allows `http,https,tcp,tls,crypto`, verifies TLS with `/etc/ssl/certs/ca-certificates.crt` and defaults to a 5 s I/O timeout. Reconnect is enabled except for streamed inputs and EOF, with a maximum delay of 2 s.

- New exports: `AudioCodecNetInitOnce`, `AudioCodecWarmUp`, `AudioDecodeGetSampleRate`, `FreeAudioMediaInfo`.
- `GetAudioMediaInfo` expands its result from 88 to 92 bytes for the APE compression level (1,000–5,000).
- `AudioCodecGetPicSkipSize` and `AudioCodecSetPicSkipSize` disappear. The Ogg packet limit drops from 8 to 3 MiB. With picture skipping enabled, `libavformat` rejects `METADATA_BLOCK_PICTURE` tags whose estimated decoded size exceeds 1,500,000 bytes (`0x744e8`).

## Streaming

### QPlay and Roon

**The stock player disables both modes.** All three checks log `QPlay/ROON temporarily disabled`.

| `mq_player` routine | Effect |
|---|---|
| `0x52cae0`, `work_mode_memery_init` | Saved work mode 7 or 8 is changed to Local (0) at boot. |
| `0x533104`, `player_handle_set_input_mode` | Rejects input mode 9 or 13. |
| `0x5342b8`, `player_handle_set_work_mode_status` | Rejects work mode 7 or 8. |

QPlay gains an [icon](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/config/img/apps/qplay/qplay_icon.png), a queue view, pagination, SQ/HQ indicators and lyric validation.

All nine [Roon profiles](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/config/roon) rename `FiiO Roon` to `SNOWSKY Roon`. The eight non-null outputs change `type` to `SNOWSKY` and add a RAAT public key named `fiio_20260327`. Only `configure_384_dop` changes `vendor`. `libroon.so` adds `start_roon_controlled` (`0xfaa0`) to register keys and allow a callback to cancel startup. These keys apply to Roon, not third-party apps.

<details>
<summary>Roon WLAN synchronization offsets (ms)</summary>

“Other” covers the seven non-null profiles besides `configure_384_dop`. Ethernet offsets, format declarations and DSD limits are unchanged.

| Format / rate order (kHz for PCM/MQA) | 2.57 other | 2.73 other | 2.57 `384_dop` | 2.73 `384_dop` |
|---|---|---|---|---|
| PCM 44.1 / 48 | 300 / 60 | 424 / 188 | 300 / 60 | 470 / 142 |
| PCM 88.2 / 96 | 143 / 65 | 241 / 165 | 143 / 65 | 214 / 162 |
| PCM 176.4 / 192 | 65 / 63 | 165 / 165 | 65 / **630** | 165 / **142** |
| PCM 352.8 / 384 | 63 / 63 | 143 / 143 | 63 / 63 | 140 / 163 |
| DSD64 / DSD128 | 132 / 75 | 172 / 140 | 132 / 75 | 142 / 140 |
| MQA 44.1 / 48 | 303 / 65 | 524 / 78 | 303 / 65 | 480 / 277 |
| MQA Core 88.2 / 96 | 141 / 63 | 266 / 135 | 141 / 63 | 283 / 133 |

PCM 705.6/768 and DSD256/512 remain at 63 ms.

</details>

### FiiO Link, NAS, AirPlay and DLNA

- **FiiO Link:** `mq_player` supports multiple clients over TCP and WebSocket `/link`, with UDP and mDNS `_fiio-link._tcp` discovery. New responses include list versions, pagination, cache status and `Retry-After` when the catalog is busy.
- **NAS:** scans track cache validity and cancellation. SMB checks whether a mount belongs to the requested account. Failed probes can preserve playback; incomplete unmounts are reported.
- **AirPlay:** FLUSH tracks packet sequence and timestamp. The player rejects stale packets, re-buffers after gaps and can retain a paused session if output fails to resume.
- **DLNA:** revised next-URI handling, metadata updates, transport actions, seek cancellation and phone-to-device volume mapping.
- **Avahi:** the player can restart the daemon and re-register services. `avahi_threaded_poll_start` now treats any nonzero `pthread_create` return as failure, not just negative values.

## Bluetooth

- The player preloads firmware, waits for the BlueZ adapter, monitors D-Bus service ownership and can restart the stack after losing a dependency.
- `fiio_bluetoothctl` replaces `bluetoothctl info` text parsing with an A2DP profile request (30 s limit) and a BlueALSA receive PCM check (2 s). Volume setup now searches for the matching stream instead of taking the first one.
- `bluealsa-aplay`, `bluealsa-cli`, `bluealsa-rfcomm` and both ALSA plug-ins check for an exact `OK` reply. Capture Resume and Drop time out after 5 s. Playback still waits indefinitely. The `bluealsa` daemon and `libbluealsa_play.so` are unchanged.

## OTA and system files

[OTA configuration](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/etc/ota_info) still points to [FiiO's user update feed](https://discpick.fiio.net/ota_patch_user.json). `mq_player` (`0x4f9d14`) accepts 1–65,536 bytes, renames the temporary download to `/usr/data/fiio/ota_patch.json` and reads `last_version`, `new_version` and `patch_url`.

The `md5_file_info.txt` download path (`0x430440`) retries failed chunks up to three attempts with a 10 s timeout and 2 s between attempts. The scripts under `/etc/ota_bin` did not change. Timezone updates now use a temporary file. One `/etc/shadow` record differs.

### Build and packaging differences

| Paths | Finding |
|---|---|
| `module_driver/bcmdhd.ko` | Only the build ID and compilation timestamp changed. |
| `BCM43438_A1.cal`, `nvram_ap6212a.txt` | Line endings only in the Git snapshots. |
| `libswresample.so.3.5.100`, `libfdk-aac.so.2.0.1` | Build flags or dates changed. Export names, function sizes and `.text` sizes match. |
| `bluetoothd` in `usr/bin`, `usr/libexec/bluetooth` and `usr/project` | BlueZ 5.54. All 2,987 procedure descriptors shifted by 32 bytes; no opcode changes found. |
| `bin/busybox`, `usr/bin/ntpdate`, `usr/sbin/ntpd`, `usr/bin/speexdec`, `usr/bin/speexenc`, `usr/bin/zlog-chk-conf`, `usr/lib/libcrypto.so.1.1` | Differences confined to build date/time strings. BusyBox 1.31.1, NTP 4.2.8p14, zlog 1.2.12 and OpenSSL 1.1.1f remain. |
| `usr/lib/libical.so.1.0.1` | Same 32 enum/name records reordered at file offset `0x3f970`; no code change. |

## Reproducing the diff

In a clone of the [firmware archive](https://github.com/linuxct/snowsky-disc-firmware-archive), use commit IDs to disambiguate branches and release tags:

```sh
old=ba9c31044da775113190afd9ec4cfc1724a3258a
new=1eda2e180b2697ed3a9184ac67c79c9ded631c1f
git diff --name-status "$old" "$new"
git diff --ignore-cr-at-eol "$old" "$new" -- lib/firmware/wifi_bcm
git diff "$old" "$new" -- etc/init.d usr/project/fiio_init.sh usr/project/config/ui/set_menu
```

<details>
<summary>Decrypted image SHA-256 hashes</summary>

Both assembled main kernels matched the OTA records. The [2.57](https://discpick.fiio.net/v257/recovery/ota_v18/ota_update.in.enc) and [2.73](https://discpick.fiio.net/v273/recovery/ota_v18/ota_update.in.enc) recovery manifests list identical images.

| Image | SHA-256 |
|---|---|
| 2.57 main `xImage` | `1a9484efcb64c391b23910306e867cb628af07e059d0d1ccc13e85269e030ed2` |
| 2.73 main `xImage` | `74c021b70d2f13c15fb0b66f98fef0e26de49b179466fb448b0a21387a6c8153` |
| 2.57 main rootfs | `111e4dd7ee3d7ff91ba7e61181690be7ffd22bd1bbd13ad513f5f015ffb302ae` |
| 2.73 main rootfs | `a6d97396d265c9df9ae7fcedc23df34fd1b1f7da30f2e0100f887380007f0073` |
| Both recovery `xImage` | `9561ccb7ad1bd752eb421509847760a5a88d4ccb49c8a75eb6710b1e9aaf9113` |
| Both recovery rootfs | `73b0f8e834d36c0fae9b23f8832df59195bd0f4252a42a1afe4dd15ce0898780` |

</details>
