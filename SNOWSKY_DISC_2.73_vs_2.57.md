# SNOWSKY DISC firmware 2.73 vs 2.57

**2.73 implements a native application launcher, not a plug-in interface.** The stock file browser recognizes a directory on the TF card containing `app.json` and an executable. Installing registers the path. Launching stops the stock UI and player, runs the app under a dedicated supervisor, and starts the stock pair again on exit. The new `libdisc_hw.so.1` exposes 18 functions for audio hardware, keys, screen, touch power and battery telemetry. It does **not** draw a UI or stream PCM for the app.

Other major changes: a separate charging screen before normal startup, a custom system background, new network decoder and FFmpeg capabilities, reworked playback and remote-control paths, and changes to both DAC drivers and battery-current reporting. **QPlay and Roon are explicitly gated off in the stock mode selectors**, despite new QPlay UI assets and substantial Roon work.

This is a static comparison of the published firmware, not a vendor SDK or a hardware test. The manifest rules, launch behavior and hardware calls below come from code paths, not just string matches. Where only diagnostics, assets or library support were found, that distinction is explicit. Addresses refer to **2.73** unless marked otherwise: virtual addresses for executables, ELF-relative values for shared libraries, and offsets into the decompressed kernel for kernel functions. Names for stripped routines describe their behavior, not recovered source names.

## 1. Evidence and scope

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

Comparing the two trees directly gives **52 paths: 5 added, 47 modified, none deleted**. The five additions are `S22chargeanim`, `charge_anim`, `libdisc_hw.so.1`, `qplay_icon.png` and `batter_charge.png`. No new SDK headers, build system, sample application, app bundle or separate launcher executable appear in the tree. Git does not preserve SquashFS ownership, most permission bits, device nodes or empty directories.

The main kernels are **outside** those trees. I reconstructed both from FiiO's [2.57 main OTA](https://discpick.fiio.net/v257/main_os/ota_v257/manifest.sha256) and [2.73 main OTA](https://discpick.fiio.net/v273/main_os/ota_v273/manifest.sha256), verified each assembled image against the decrypted `ota_update.in.enc`, decompressed the embedded gzip payload and compared its MIPS code and symbol tables. Recovery equality is based on the image records in the [2.57](https://discpick.fiio.net/v257/recovery/ota_v18/ota_update.in.enc) and [2.73](https://discpick.fiio.net/v273/recovery/ota_v18/ota_update.in.enc) recovery manifests, not on encrypted chunk filenames.

## 2. The app format and installation model

### A minimal package

An illustrative layout on the card, as seen by the device:

```text
/tmp/sdcard/Apps/Meter/
├── app.json
├── meter
└── icon.png
```

```json
{
  "schema_version": 1,
  "name": "Meter",
  "executable": "meter",
  "icon": "icon.png",
  "audio_mode": "self",
  "power_manage": "y",
  "long_press_exit": "y"
}
```

Only `schema_version` and `executable` are required. `Apps/Meter` is illustrative, **not** a required hierarchy. This example matches the parser; it has not been installed on a physical DISC. The `app.json` shipped under `/usr/project/config/ui/set_menu/` is a translated **stock menu**, not an example of this manifest.

### Exact parser contract

The file-browser view checks the current directory under `/tmp/sdcard` for a regular file named exactly `app.json` (`mq_ui` `0x45bd5c`, confirmation around `0x45bc74`). The parser at `0x43515c` accepts **1–4,096 bytes**, reads precisely the file length, checks EOF, rejects embedded NUL bytes and requires a complete JSON parse. Lookup is case-sensitive (`0x4a53ac` → `0x4a5238`).

| Field | Accepted value | Omission or invalid input |
|---|---|---|
| `schema_version` | JSON **number** equal to `1` | Missing, another value or the string `"1"` fails installation. |
| `executable` | A single filename, 1–127 bytes, characters `A–Z a–z 0–9 . _ -` only; not `.` or `..` | Required. No paths, arguments or whitespace. Must resolve to an executable regular file beside the manifest. |
| `name` | Nonempty string, at most 127 **bytes**, no CR or LF | Missing or invalid falls back to the executable filename. |
| `icon` | Sibling filename ending in lowercase `.png`, with a nonempty stem; no slash, CR or LF | Optional. A bad name is ignored; unreadable or unsuitable artwork does not make the executable invalid. |
| `audio_mode` | String `"self"` or `"managed"` | Default `"self"`; other values fail. |
| `power_manage` | String `"y"` or `"n"` | Default `"y"`; JSON booleans and numbers fail. |
| `long_press_exit` | String `"y"` or `"n"` | Default `"y"`; same strict string check. |

The UI builds sibling paths in a 4,096-byte buffer. The manifest and executable must already be canonical, absolute paths beginning `/tmp/sdcard/`, without CR/LF. It compares `realpath()` with the supplied path, checks file type and tests read or execute access as appropriate (`0x434fa0`, `0x435094`). A symlink or a nested executable path is not a substitute. The parser does not require an ID, version string, author, argument list or SDK identifier. No interpretation of extra fields was found in the install path.

**Icon limit:** `0x435f54` checks a readable canonical regular file, **≤262,144 bytes**, a PNG signature, a 13-byte `IHDR` and width and height **each 1–180 pixels**. The dimensions need not be equal. The launcher also checks the image decoder's reported dimensions. This is separate from the 360 × 360 system-background importer.

### What “install” actually saves

- The browser offers “Install this app?” and reports success with “Open it from the home screen.” The stock home view allocates **five built-in entries plus the registry length** (`0x433ec4`). The translated sixth label is not a one-app limit. No fixed app-count cap was found in the registration routine.
- `0x435c6c` uses the **absolute executable path** as the identity. Reinstalling that path replaces its entry; a different path appends another. Changing only the display name does not create a new identity.
- `/usr/data/fiio/third_party_apps.json` is a JSON **array**. Each record contains `path`, `name`, optional `icon` (absolute path), and booleans `self_audio`, `power_manage`, `long_press_exit`. These are **not** the input manifest's field types. `managed` becomes `self_audio: false`.
- The reader and writer enforce a **1 MiB** registry size ceiling. Updates use a temporary file, `fsync`, close and rename (`0x434df8`, `0x435a34`). If the array file is absent, `0x4356fc` understands an older single-entry `/usr/data/fiio/third_party_app` text record and attempts to recover metadata from the sibling manifest. This is evidence of compatibility code, not proof that 2.57 offered this feature.
- “App management” removes an entry, **not the card files** (`0x435de8`, `0x45e204`). The home launcher reads the stored options and rechecks the executable, not the entire manifest. Reinstall after changing manifest fields. Removing or moving the card files can leave a visible but unavailable entry.

## 3. What happens when an app runs

The source of truth for the process handoff is [2.73 `fiio_init.sh`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/fiio_init.sh#L40-L192), compared with [2.57](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/ba9c31044da775113190afd9ec4cfc1724a3258a/usr/project/fiio_init.sh). The existing `S98FIIO` starts this script. The other half is in [`mq_ui`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/bin/mq_ui) `0x43611c` and [`mq_player`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/bin/mq_player) `0x52d700`.

```mermaid
sequenceDiagram
    participant UI as Stock mq_ui
    participant Init as fiio_init.sh
    participant Player as Stock mq_player
    participant Host as New mq_player --app
    participant App as Card executable
    UI->>Init: Publish validated launch request
    Init->>Init: Check card, path and options
    Init->>UI: Stop
    Init->>Player: Stop
    Init->>Host: Start in app directory
    Host->>Host: Prepare selected hardware services
    Host->>App: fork and execl
    loop While app is active
        Init->>Init: Feed watchdog
        Host->>Host: Check child, optional keys and charging
    end
    App-->>Host: Exit, or session is stopped
    Host->>Host: Clean up process group and hardware handles
    Host-->>Init: Session status
    Init->>UI: Start with third_party_return
    Init->>Player: Start normal player
```

### Supervisor and process contract

1. The UI writes four newline-terminated fields: absolute executable path, audio mode, power-management flag, long-press flag. It creates a temporary file in `/run/fiio-apps`, then uses `link()` to publish `launch` without replacing a pending request. This is a one-request handoff, not a persistent queue. The startup script creates the directory with mode `0700` and clears stale requests.
2. The script checks the card mount, physical directory and executable again. It tracks the actual UI/player child PIDs rather than relying on the old process-name checks and five-second poll. It sends `TERM`, allows up to ten 50 ms waits, then uses `KILL` and reaps the processes. It also stops `udhcpc`, `wpa_supplicant`, `curl`, `wget`, `bluetoothd`, `bluealsa` and `brcm_patchram_plus`. **Do not assume stock playback, Bluetooth or Wi-Fi management survives the transition.** This does not establish that the network interface itself is down.
3. In the app directory it runs `mq_player --app ./<filename> self|managed y|n y|n`. These arguments are for the **host**. The actual child gets `execl(path, path, NULL)`: only `argv[0]`, normally `./meter` in the example. Resolve assets relative to the app directory. The script's library search path is `/usr/lib:/usr/lib/pulseaudio/:/usr/data/lib:/usr/data/lib/ffmpeg`; it does not add the app directory.
4. The child starts its own process group and requests `SIGKILL` on host death. The host tracks it with `waitid`, handles `SIGINT`/`SIGTERM`, and on teardown signals the **group** with `SIGTERM`, waits up to roughly one second and follows with `SIGKILL`. Keep the main process alive and save state promptly; do not rely on background workers surviving the main process.
5. The outer script feeds the watchdog while the session runs and logs failures/status to `/usr/data/fiio/log/process_failed.txt`. It restarts the pair even after a failed app session. `FIIO_UI_STARTUP_REASON=third_party_return` bypasses the normal opening animation (`mq_ui` `0x495544`); ordinary startup uses `boot`. This variable belongs to the **stock UI**, not the card app.

### What the three options control

| Option | Observed behavior in `mq_player` |
|---|---|
| `audio_mode: "self"` | Skips the host's DAC/PCM setup. Appropriate for a silent tool or an app that takes control of the audio hardware itself. The child path does **not** explicitly set `FIIO_APP_AUDIO_MODE=self`. |
| `audio_mode: "managed"` | Host prepares the route, both DACs and a PCM test configuration before the fork. It sets `FIIO_APP_AUDIO_MODE=managed` in the child. Failure during preparation aborts the launch. |
| `power_manage: "y"` | Host takes charge of USB-C sink/charging management. Initialization failure can abort launch. It is not a general display-sleep API. `"n"` skips this service, not the outer watchdog. |
| `long_press_exit: "y"` | Host finds the `x2000_key` evdev device. A press event `(EV_KEY, 264, 1)` ends the session and returns to stock. Failure to open the listener prevents launch. `"n"` skips that listener; the app needs its own usable exit path. |

**Managed audio is preparation, not a sound server.** At `0x5275b0` the host opens TinyALSA mixer card 0, sets `LO3_MUX` to `LI11` (DMA3 → I²S3), opens `/dev/cs43131` and `/dev/cs43131c`, programs rate index 2 and attenuation byte `0x48` on both, then unmutes. It opens playback `hw:0,3`, two channels, 48,000 Hz, 1,920 frames per period, two periods, TinyALSA format **7**. The installed `libtinyalsa.so.1.1.1` maps that value to ALSA format **10**, signed 32-bit little-endian. The host calls `pcm_prepare` and **closes the PCM before executing the app**. It retains the DAC descriptors until teardown (`0x52754c`). The application must still supply audio samples through its own stream. Do not equate this initial configuration with the full hardware rate list below.

**Charging while an app is running.** `0x524390` reads `CHARGE_PROTECT` from row 1 of `SYSCONFIG` in `/usr/data/fiio/db/sysconfig.db`. If unavailable, it defaults to the 80% limit. It opens the SGM41513 charger, AW35615 USB-C controller and ADC, switches to sink mode and disables OTG. `0x524100` checks USB presence, ADC >500 in driver units and, when protection is active, battery capacity <80%. The host polls the child/input with a 100 ms timeout, schedules charge checks at about 330 ms and retries failed runtime initialization after about 5 s. These are separate from the early-boot charger in section 6.

## 4. Native development reference

### Target ABI

| Property | Evidence in the shipped executables and library |
|---|---|
| Processor / ABI | ELF32 **little-endian MIPS32r2**, O32, hard float, 32-bit GPRs, 64-bit FPU registers, **NaN2008** |
| Executable interpreter | `/lib/ld-linux-mipsn8.so.1` |
| Runtime | glibc 2.29, `libstdc++.so.6.0.24`, TinyALSA 1.1.1, ALSA `libasound.so.2` |
| Kernel compiler banner | Ingenic GCC 7.2.0, `xburst2(fp64)+glibc2.29`; evidence for the target, not a requirement to use that exact compiler |
| New library | [`/usr/lib/libdisc_hw.so.1`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/lib/libdisc_hw.so.1), 15,596 bytes, SONAME `libdisc_hw.so.1`, needs `libtinyalsa.so.1` and `libc.so.6` |

**Build implication:** a generic `mipsel` compiler alone does not establish compatibility. Check the compiler's sysroot and `readelf -h -A -l` output for the ABI above. GCC target options corresponding to the observed attributes include `-EL -mips32r2 -mabi=32 -mhard-float -mfp64 -mnan=2008`; they cannot turn an incompatible libc into a matching one. The tree has the versioned hardware library but no `libdisc_hw.so` linker symlink. GNU ld can select the exact file with `-l:libdisc_hw.so.1` in a matching development sysroot. Neither stock executable lists it as a dependency. Its placement and API suggest an app-facing library; the firmware does not identify a public SDK revision.

### Reconstructed `libdisc_hw.so.1` ABI

The following are inferred C declarations, **not a vendor header**. The exported names and offsets are exact. `disc_audio` is a local name for an opaque handle; argument names, source-level typedefs, some signedness and enum labels are not recoverable. All scalar arguments and outputs shown are 32-bit. Functions return `0` on success or a negative target errno unless noted.

```c
typedef struct disc_audio disc_audio;

int  disc_hw_audio_open(disc_audio **out, int hz);                   /* 0x1b18 */
void disc_hw_audio_close(disc_audio *h);                             /* 0x1a4c */
int  disc_hw_audio_set_attenuation(disc_audio *h, unsigned a,
                                  unsigned b);                      /* 0x14ac */
int  disc_hw_audio_set_mute(disc_audio *h, int mute);                /* 0x1558 */
int  disc_hw_audio_set_rate(disc_audio *h, int hz);                  /* 0x1600 */
int  disc_hw_audio_set_filter(disc_audio *h, unsigned index);        /* 0x175c */
int  disc_hw_audio_set_dre(disc_audio *h, int enable);               /* 0x18a4 */
int  disc_hw_audio_set_power(disc_audio *h, int on);                 /* 0x1938 */
int  disc_hw_backlight_get(unsigned *pct);                           /* 0x1e08 */
int  disc_hw_backlight_set(unsigned pct);                            /* 0x1ef0 */
int  disc_hw_battery_current_raw(int *out);                          /* 0x2088 */
int  disc_hw_battery_voltage_uv(int *out);                           /* 0x20ac */
int  disc_hw_battery_temperature_decic(int *out);                    /* 0x20d0 */
int  disc_hw_touch_set_awake(int awake);                             /* 0x20f4 */
int  disc_hw_screen_set(unsigned pct);                               /* 0x214c */
int  disc_hw_keys_open(void);                                        /* 0x22dc */
int  disc_hw_keys_read(int fd, unsigned *code, int *value);           /* 0x2504 */
int  disc_hw_key_from_code(unsigned code);                           /* 0x2620 */
```

#### DAC control

- `audio_open` clears the output pointer, validates the requested rate, allocates a 28-byte context and takes a nonblocking exclusive lock on `/run/disc-hw-audio.lock`. A competing library user gets `-EBUSY`. It selects the same mixer route as managed mode. **Open powers up and unmutes** at raw attenuation `72,72`. Treat the initial volume as hardware-specific; do not assume silence. The library does not open a PCM playback stream.
- Rate indices 1–8 in order (`0x3338`): **44,100; 48,000; 88,200; 96,000; 176,400; 192,000; 352,800; 384,000 Hz**. Both open and set-rate enforce this list. It does not imply DSD or 768 kHz support through this API.
- Attenuations `a` and `b` are independent bytes, **0–255**, sent to the primary and secondary DAC respectively. Physical left/right assignment and dB conversion were not established. Filter indices `0…5` map in order to `00 80 c0 40 20 02` hex (`0x3330`). The library does not name the filters. DRE is a `0/1` control on the primary.
- Rate/filter changes mute first and restore the previous mute state on success. A failure can leave the pair muted or partially updated. Power-on after explicit power-off replays cached settings and **leaves the hardware muted**. Explicitly unmute when ready. `audio_close(NULL)` is harmless; normal close releases descriptors and memory, without an explicit mute, power-off or mixer restore. Serialize calls on one handle.
- Useful error cases: `-EINVAL` for bad ranges, rates or required pointers, `-ENODEV` for missing mixer/control, `-ENOMEM` for allocation failure, and `-EHOSTDOWN` (MIPS `-147`) for ordinary controls while powered off. Use the return value; host-machine errno numbers are not necessarily the target's.

For matching library calls to kernel traces, initialization helper `0x112c` uses primary power-up `0x20004d30`, power-down `0x20004d2f`, mute/unmute `0x20004d2d`/`0x20004d2e`. Byte requests share prefix `0x80014d`: suffixes `38/3c` receive 3 then 0, `34/36` the rate index, `29/32` zero, `2d/42` and `2f/44` the two attenuation settings, `46` DRE, `3e/40` the filter. Filter and DRE start uncached, not forced to a particular value. These describe the 2.73 implementation, not a promise of stable driver ABI.

#### Screen, input and battery

- `backlight_get/set` use `/sys/class/backlight/backlight/{brightness,max_brightness}`. Percent is 0–100; writes round `(max × pct + 50) / 100` down to an integer, with minimum raw 1 for a positive percentage. This controls brightness, not touch or panel power.
- `screen_set(0)` saves brightness, sets it to zero and switches off `/dev/lcd_st77916`, attempting brightness rollback on failure. `screen_set(1…100)` powers the panel, waits 100 ms and sets brightness. `touch_set_awake(0/1)` separately sleeps/wakes `/dev/cst816t`. Panel requests are `0x2000ef01/02`, touch requests `0x2000ef03/04`.
- The stock UI configures **360 × 360** at `0x403dbc`. It queries `/dev/fb0` for fixed and variable screen parameters, maps the framebuffer, uses page flips and waits for vsync (`0x5792f0`). New diagnostics say DISC flushing stops if double buffering is unavailable or page flip/vsync fails. Query geometry, stride and pixel format rather than deriving them from image files.
- Touch coordinates come from the evdev device named `cst816t`, **not** the touch-power API. Stock code resolves the event number and opens `/dev/input/event%d`. It handles `ABS_X/Y`, `ABS_MT_POSITION_X/Y`, tracking ID and touch/button events (`0x57a020`, `0x57a1d0`). No exported window management, rendering, gesture or touch-coordinate functions were found in `libdisc_hw`.
- `keys_open()` finds the exact evdev name `x2000_key` and returns a **nonnegative fd** opened read-only, nonblocking and close-on-exec. The caller closes it. `keys_read` consumes 16-byte target events, skips non-`EV_KEY`, returns **1** for an event, `-EAGAIN` when drained and `-EIO` on EOF/short reads. It passes through Linux values 0/1/2 for release/press/repeat. `key_from_code` returns the logical family, or 0 for an unknown code.

| Logical ID | Physical button | Codes grouped by the library | Long-press code emitted by kernel timer |
|---|---|---|---|
| 1 | Power | 259, 264, 265 | 264 |
| 2 | Play | 250, 268, 269 | 268 |
| 3 | Volume down | 252, 262, 267 | 262 |
| 4 | Volume up | 251, 263, 266 | 263 |

The ID table is at library `0x32e0`. Physical names come from cross-checking `key_probe` (`0x4958b4`, GPIO labels `power_up_key`, `vol_up_key`, `vol_down_key`, `play_key`) with `keys_long_press_timer` (`0x4950b4`) and `key_work_handler` (`0x4952dc`). The timer emits dedicated codes; the app host does **not** time a standard `KEY_POWER` event itself. Preserve the raw code if gesture distinctions matter.

- Battery accessors read decimal values from `/sys/class/power_supply/cw221X-bat/{current_now,voltage_now,temp}`. Voltage and temperature API names specify µV and tenths of °C. Current is deliberately named **raw**; see the changed kernel arithmetic below. No exported charge-percentage getter exists. The stock programs read `capacity` separately.

## 5. Changes below the rootfs: Linux and drivers

Both `xImage` files have a U-Boot header naming `Linux-4.4.94`, load and entry address `0x80f00000`, and different data CRCs. The wrapper says uncompressed but contains a self-decompressing kernel with gzip at file offset `0x4260`. Both unpack to **10,170,640 bytes** and contain **53,223 kallsyms entries**. The symbol names are effectively stable; comparing functions by name rather than by raw file offset exposes changes that a version-string comparison misses.

| Kernel routine | 2.57 → 2.73 | Consequence |
|---|---|---|
| `cs43131_ioctl` | 1,732 → 1,772 bytes between symbols; new offset `0x482b1c` | Revised bad-command, user-copy and write-result paths. The new code has explicit negative error returns including `-EFAULT`. |
| `cs43131c_ioctl` | 1,104 → 1,144 bytes; `0x483f0c` | Matching checks on the second DAC, including propagation of failed register writes in paths that previously continued. |
| `cw_get_current` | Same 204-byte span; `0x484f3c` → `0x484fe0` | Arithmetic and scaling changed substantially despite identical function length. |

The CW221x driver still reads a signed 16-bit measurement and selects a factor of 1,600 or 3,815 according to the chip firmware field. For a valid reading `r` and factor `k`, the old code divides `r × k` by 2,000 and then by 1,000. The new code multiplies `r × k` by 1,000 **before** signed division by 2,000. Integer division truncates toward zero. The property getter returns the cached current field directly. For example, `r = 100`, `k = 1600` yields **0 vs 80,000**. This is a change in reported units/precision, not evidence that the hardware draws more current. Do not reuse a 2.57 display conversion without testing sign and scale against a meter.

The external Broadcom `module_driver/bcmdhd.ko` is a different case: only the 20-byte build ID and nine compilation date/time bytes changed. The driver still identifies as `101.10.591.91.40 (20241105-1)(fe3ee42)` with the same 4.4.94 MIPS32_R2 vermagic. `lib/firmware/wifi_bcm/BCM43438_A1.cal` and `nvram_ap6212a.txt` differ only in line endings in the published trees. No evidence of radio retuning there.

## 6. Charging before normal boot

New [`S22chargeanim`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/etc/init.d/S22chargeanim) runs synchronously before `S98FIIO` if `/usr/data/power_off_mark` exists. `mq_player` (`0x5261b0`) writes a numeric flag at shutdown; the **existence** of the file selects the early boot path, while the **value** selects the charge limit. The script redirects `/usr/bin/charge_anim` output to `/usr/data/charge_anim.log` and removes the marker when the program returns.

The new [1,671,556-byte program](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/bin/charge_anim) has its own display and power loop (`0x40143c`, `0x401e94`, `0x401fd0`):

- It selects USB-C sink mode and waits up to about **1.5 s** for input, sampling at 50 ms intervals. It checks both the USB controller and ADC >500. Failure to detect a charger at entry returns to the boot sequence; that is distinct from losing a charger during the animation.
- During charging it samples capacity and temperature about once per second. It gates charging on input presence, temperature **0–550 deci-°C** inclusive, and capacity below 80% when the marker is nonzero. Separate messages cover temperature too low/high, unavailable temperature and an unresponsive charger.
- It reads `SCREEN_ROT` from `sysconfig.db`, draws on `/dev/fb0` and uses the new 29 × 48 RGBA `batter_charge.png` with existing battery images. The display has a roughly 30 s timeout. A sustained GPIO button press of about 2 s exits the loop to normal startup. Losing input during the session starts a **five-second** countdown, then disables charging, blanks the display and invokes power-off.

This is a Linux userspace charging mode, not a replacement recovery image or evidence of a bootloader update.

## 7. UI, library and playback changes

### Background, settings and USB

- **System background** now offers Default, Custom, Choose image and Black overlay. `mq_ui` `0x48b208` lists directories and case-insensitive `.png`, `.jpg`, `.jpeg`, `.bmp` files. Empty/unreadable files have separate errors. `mq_player` `0x4a2c6c` converts to **360 × 360**, writes a temporary file and renames it to `/usr/data/fiio/system_background.png`. Internal errors name a JPEG writer, so the extension alone does not establish the on-disk encoding.
- `/usr/data/fiio/system_background.conf` stores two decimal integers: custom enabled `0/1` and overlay `0…100`. `0x48b94c` checks the image is readable and maps the percentage to 8-bit opacity. The compiled initial overlay value is **40%**. This is distinct from lock-screen artwork.
- The [menu resources](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/config/ui/set_menu) add “Third-party app” after Streaming in all 11 locale blocks. English “Category” becomes “Library” in `app.json` and `classify_playlist.json`. `others.json` adds “Please connect the USB device” and translations. The binary also contains app management, install/uninstall and wallpaper messages outside these resource files.
- New Chinese UI text includes **Enable ADB**, starting/enabled, player-not-executed and daemon-not-started statuses, and a USB debugging prompt. `mq_player` adds FunctionFS mount and USB device-controller binding handling. `adbd` and gadget code already existed in 2.57. The text is evidence of new UI/status handling, **not** proof that debugging is available by default or exposed in every retail menu.
- `mq_player` `0x524964` explicitly refuses mass-storage mode after a failed TF unmount. Mount-table checks, storage sync/unmount errors, PC/phone reporting, UAC readiness replies and cancellation when the requested mode changes are new. USB playback inspects `/proc/asound/card%d/stream%d` instead of assuming stream 0, tracks supported rates/channels and logs input bits, output bits and native mode (`0x49acd0`, `0x49b248`, `0x49d2ec`). No new maximum DAC rate follows from these changes.

### Library and playback engine

The following deltas are visible in `mq_player`'s new SQL, calls, protocol fields and error paths. They establish what the code handles, not measured speed or audio-quality improvements.

| Area | Evidence and likely user-visible effect |
|---|---|
| Library grouping and sorting | New queries use `COALESCE(ALBUM_ARTIST, ARTIST)`, artist+album and genre filters, counts and paginated `LIMIT/OFFSET`. Disc and track numbers of zero sort after known numbers, then title/name sort codes break ties. This matters for compilations and multidisc albums. |
| Indexing and playlists | Savepoints and rollback paths for `fiio_media_scan` (`0x47f19c`), `fiio_song_batch`, `fiio_custom_add` and `fiio_custom_delete`. Path matching distinguishes CUE, ISO, M3U and track. Conditional playlist name/path updates avoid rewriting equal values. |
| Resume | A dedicated `play_memory_worker` tracks storage/playback ownership, cancellation and NAS recovery. Saved state includes M3U status alongside CUE, ISO, NAS, position and track. The UI has a bounded wait for boot song information. |
| Metadata | A separate `/proc/self/exe --fiio-media-info` probe returns tagged `FIIO_MEDIA_INFO_V1` output (`0x46a20c`). Diagnostics identify stage, elapsed time and NAS context. New serialization fields include ReplayGain track/album gain and peak, CUE text, artwork/lyric lengths, sample rate, channel count and bit depth. Fields do not by themselves prove ReplayGain processing. |
| Cover lookup | Apple/iTunes search already existed. New templates vary entity and limit and omit the former `explicit=false`. The code references storefronts, artist/album/title matching, an ICU Traditional→Simplified Han transform, a search budget, and distinct no-match, lookup and load failures. Cover writes use temporary names. |
| Seek, handoff and output | New diagnostics distinguish quiescing workers/output, dropping or silencing queued PCM, resetting the sample-rate converter and retaining buffers/progress on failed seek. Late next-track handoffs can be rejected. Unavailable outputs can leave playback stopped rather than retrying endlessly; Bluetooth switching remembers whether playback was already stopped. |
| EQ | New multi-preset name get/set handlers, range/hex validation, `EQ NAME` UI text and custom-name persistence. Invalid PEQ filter types fall back to peak. There are new sample-limit checks, buffer allocation failure paths and resume-after-EQ-change diagnostics. |

## 8. New decoder capabilities, with limits

### FFmpeg and FiiO decoding

The embedded FFmpeg build remains **4.2.2**. Configuration and registration tables in `libavcodec.so.58.54.100` and `libavformat.so.58.29.100` show the following changes:

| Added | Important distinction |
|---|---|
| AC-3 and E-AC-3 decoders | No standalone AC-3 demuxer found. A decoder alone does not make every file extension browsable. |
| Matroska/WebM, HLS and MPEG-TS demuxers | Audio extraction is plausible. No registered video decoders, raw MPEG-TS or WebM DASH demuxer found. This is not a video player announcement. |
| AAC-LATM and AC-3 parsers, `crypto` protocol | AAC-LATM decoding, HTTP(S), TLS, Opus, DSD/DST already existed. The HLS code explicitly reports SAMPLE-AES unsupported. |
| `av_lzo1x_decode` in `libavutil.so.56.31.100` | Additional decompression support, not a new audio codec. |

[`libfiio_decoder.so`](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/lib/libfiio_decoder.so) grows from **50,788 to 67,408 bytes**. It now exports a separate network decoder:

| Entry | ELF value | Recovered role |
|---|---|---|
| `FiioNetworkOpen` | `0xb4b4` | Eight handle slots, HTTP(S) input, best audio stream selection and decoder setup. |
| `FiioNetworkRead` | `0xbf80` | Packet/frame decoding and conversion to signed 32-bit stereo PCM. |
| `FiioNetworkSeek` | `0xc910` | Conditional seeking, including FLAC STREAMINFO and packet-position logic. |
| `FiioNetworkGetMetadata` | `0xd4a8` | Title, artist, album, codec and bitrate lookup. |
| `FiioNetworkClose` | `0xd778` | Release the handle and associated decoder state. |

Open supplies FFmpeg with `protocol_whitelist=http,https,tcp,tls,crypto`, `tls_verify=1`, the existing `/etc/ssl/certs/ca-certificates.crt`, default `rw_timeout=5000000` µs, `reconnect=1`, `reconnect_streamed=0`, `reconnect_at_eof=0` and `reconnect_delay_max=2`. **The stock `mq_player` does not directly import the five `FiioNetwork*` symbols.** This is a real library capability, not evidence of a new retail streaming service or a supported public app ABI.

Other decoder changes:

- Adds `AudioCodecNetInitOnce`, `AudioCodecWarmUp`, `AudioDecodeGetSampleRate` and `FreeAudioMediaInfo`. Warm-up prepares formats/codecs/resampling and advises mapped executable pages.
- `GetAudioMediaInfo` grows its result allocation from 88 to 92 bytes and records APE compression levels 1,000–5,000 in steps of 1,000. Do not assume the old private struct layout is a stable API.
- Removes `AudioCodecGetPicSkipSize` and `AudioCodecSetPicSkipSize`. Ordinary metadata paths can skip picture data and record its size separately. Ogg packet rejection threshold changes **8 → 3 MiB**. With picture skipping active, `libavformat` rejects estimated decoded `METADATA_BLOCK_PICTURE` sizes **over 1,500,000 bytes** before copying the tag (`0x744e8`). Large embedded covers are worth testing on upgrade.
- `libswresample.so.3.5.100` and `libfdk-aac.so.2.0.1` retain exported function names/sizes and code-section sizes. Build flags/date strings changed; no demonstrated new resampler or FDK-AAC behavior. `libavdevice` and `libavfilter` are unchanged.

## 9. Remote control, streaming and storage

### QPlay and Roon: substantial work, explicit gate

QPlay code was already in 2.57. Version 2.73 adds an 86 × 23 RGBA [QPlay icon](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/config/img/apps/qplay/qplay_icon.png), `qplay_cur_list.c` UI paths, queue pagination and publication, current track/index, SQ/HQ indicators, lyric and queue validation and a pipe-service thread. But the new player contains **three independent mode checks**:

| `mq_player` routine | Effect |
|---|---|
| `0x52cae0`, `work_mode_memery_init` | Saved work mode 7 or 8 is changed to Local (0) at boot. |
| `0x533104`, `player_handle_set_input_mode` | Rejects input mode 9 or 13. |
| `0x5342b8`, `player_handle_set_work_mode_status` | Rejects work mode 7 or 8. |

All three diagnostics say `QPlay/ROON temporarily disabled`. This establishes the behavior of those stock paths, not which service each number denotes, or why the vendor disabled them.

All nine [Roon profiles](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/usr/project/config/roon) change `auto_name` from `FiiO Roon` to `SNOWSKY Roon`. The eight non-null outputs change `type` from `fiio` to `SNOWSKY` and add a `code_signing_keys` public-key entry named `fiio_20260327`. Only `configure_384_dop` also changes `vendor` from `FiiO` to `SNOWSKY`. `configure_null` changes name only. Version `0.5.9`, format declarations, DSD mode and maximum rate, MQA declarations and Ethernet offsets stay the same.

`libroon.so` adds `start_roon_controlled` (`0xfaa0`), now imported by the player. It reads key entries, checks the public-key string length and uses the existing RAAT key-registration API. A callback can gate startup; `start_roon` wraps the new routine without a callback. Stop now locks and checks running state. These are **Roon** settings, not app-manifest signing requirements or evidence of certification.

**WLAN synchronization offsets**, in milliseconds converted from `wlan_sync_offset_ns`. “Other” covers `configure_48`, `configure_96`, `configure_192_{d2p,dop}`, `configure_384_d2p` and `configure_768_{d2p,dop}`. Values in a cell follow the rate order in that row.

| Format / rate order (kHz for PCM/MQA) | 2.57 other | 2.73 other | 2.57 `384_dop` | 2.73 `384_dop` |
|---|---|---|---|---|
| PCM 44.1 / 48 | 300 / 60 | 424 / 188 | 300 / 60 | 470 / 142 |
| PCM 88.2 / 96 | 143 / 65 | 241 / 165 | 143 / 65 | 214 / 162 |
| PCM 176.4 / 192 | 65 / 63 | 165 / 165 | 65 / **630** | 165 / **142** |
| PCM 352.8 / 384 | 63 / 63 | 143 / 143 | 63 / 63 | 140 / 163 |
| DSD64 / DSD128 | 132 / 75 | 172 / 140 | 132 / 75 | 142 / 140 |
| MQA 44.1 / 48 | 303 / 65 | 524 / 78 | 303 / 65 | 480 / 277 |
| MQA Core 88.2 / 96 | 141 / 63 | 266 / 135 | 141 / 63 | 283 / 133 |

PCM 705.6/768 and DSD256/512 remain at 63 ms. These are configured compensation values, not measured latency.

### FiiO Link, NAS, AirPlay and DLNA

- **FiiO Link:** older socket-loop diagnostics disappear from `mq_ui`. The player has a multi-client Link implementation with TCP, WebSocket `/link`, UDP discovery and mDNS `_fiio-link._tcp`. Discovery fields advertise device, MAC, TCP port, WebSocket port and protocol (`0x4ae530`, `0x510630`). New paths track per-client queues, heartbeat/pong timeouts, framing, resynchronization and disconnect reasons. This is a transport change, not the first appearance of FiiO Link.
- **Remote browsing:** new list-version responses cover current, custom, favorite, media, directory, NAS and wallpaper lists. Headers include `X-Browse-Cache`, `X-Cover-Cache`, start/total/mark positions and `Retry-After`. Replies distinguish catalog updates, changed playback and busy/unavailable directory, cover or media work. This supports cached and paginated clients without assuming that every request sees the same library snapshot.
- **NAS:** new `nas_operation.c` paths separate scan completion, cache validity, cancellation, mount ownership and unmount cleanup. SMB checks whether an existing mount matches the requested account; NFS and SMB have explicit timeout/transfer-size handling. The code can retain previous playback after a failed probe, and reports incomplete unmounts rather than assuming success. NAS configuration queries now include ordered pages and deletion by ID.
- **AirPlay:** RTSP request-size and setup-wait checks, player ownership, FLUSH sequence/timestamp tracking, old-packet rejection, packet-gap rebuffering and queued PCM replacement/silencing are visible. DACP pause commands track generations and confirmation. A failed output resume can retain the paused session. These are code paths, not a claim of AirPlay 2 support.
- **DLNA/UPnP:** new transport/next-URI replacement, metadata publication, play-mode and transport-action handling, phone-to-device volume mapping, seek/cancellation and renderer error paths. Avahi code now distinguishes daemon loss, registration/collision and client recreation, including bounded restart attempts.

## 10. Bluetooth and remaining changed files

### Bluetooth paths that changed behavior

- The player's new firmware worker discovers the platform rfkill device, preloads firmware, waits for the BlueZ adapter, watches D-Bus service ownership and can rebuild the stack when dependencies disappear. Logs separate sink capture, source metadata, reconnect cancellation, teardown and temporary PCM `EPIPE` from permanent playback failure.
- `fiio_bluetoothctl` changes saved-device A2DP reconnect from parsing `bluetoothctl info` output to a bounded Audio Source profile request and verification of the matching BlueALSA receive PCM (`0x416858`, command helper `0x427b44`). Limits are 30 s and 2 s respectively. Initial volume setup (`0x40f734`) now scans multiple PCM lines, skips if the receive stream is absent and retries errors up to three times one second apart. Unmute and `127 127` are unchanged.
- `bluealsa-aplay`, `bluealsa-cli`, `bluealsa-rfcomm` and both `usr/lib/alsa-lib/libasound_module_{ctl,pcm}_bluealsa.so` plug-ins have revised control transport. The plug-ins export `bluealsa_dbus_pcm_ctrl_send_timeout`. The helper checks poll results and requires the exact two-byte `OK` response. The PCM plug-in's **capture** Resume and Drop paths use **5,000 ms** (`0x7234`, `0x70fc`); playback and the legacy wrapper retain indefinite waits. Stop errors now propagate. `bluealsa` itself and `libbluealsa_play.so` are byte-identical; client version remains 4.0.0.
- `libavahi-common.so.3.5.4` fixes thread-start error handling at `avahi_threaded_poll_start` (`0x7704`): the old code tested `pthread_create() < 0`; the new code treats any nonzero return as failure, sets `errno` and returns `-1`.

### OTA and system maintenance

The [OTA settings](https://github.com/linuxct/snowsky-disc-firmware-archive/blob/1eda2e180b2697ed3a9184ac67c79c9ded631c1f/etc/ota_info) still use `https://discpick.fiio.net` and a user build. The duplicate `type=user` line is gone. `etc/product_version/version.in` changes `MAIN_OS_VER` 257 → 273, not `RECOVERY_OS_VER`. `usr/lib/os-release` changes the Buildroot revision, not the base release. One `/etc/shadow` record differs; the snapshots alone do not establish a change to interactive login behavior.

The player still builds the [user discovery URL](https://discpick.fiio.net/ota_patch_user.json) from the OTA site. `0x4f9d14` downloads via a unique temporary file, checks for **1–65,536 bytes**, renames to `/usr/data/fiio/ota_patch.json` and processes `last_version`, `new_version` and HTTP(S) `patch_url` records. A separate download path (`0x430440`) uses `md5_file_info.txt`, checks each chunk, and now logs distinct download and MD5 failures with **up to three attempts**, a 10 s wget timeout and 2 s retry delay. Do not confuse that code path with the SHA-256 image records used to compare these OTAs. The scripts under `/etc/ota_bin` themselves did not change. Timezone handling also gains a temporary `/usr/data/localtime.XXXXXX` path in place of the older shell-copy template.

### Changed bytes without a demonstrated feature change

| Paths | Finding |
|---|---|
| `usr/bin/bluetoothd`, `usr/libexec/bluetooth/bluetoothd`, `usr/project/bluetoothd` | Three matching copies per build, BlueZ 5.54. Same 652,704-byte code size, 2,987 procedure descriptors shifted by 32 bytes, no opcode change identified; consistent with relinking. |
| `bin/busybox`, `usr/bin/ntpdate`, `usr/sbin/ntpd`, `usr/bin/speexdec`, `usr/bin/speexenc`, `usr/bin/zlog-chk-conf`, `usr/lib/libcrypto.so.1.1` | Differences confined to build date/time strings. BusyBox 1.31.1, NTP 4.2.8p14, zlog 1.2.12 and OpenSSL 1.1.1f remain. |
| `usr/lib/libical.so.1.0.1` | Same 32 enum/name records reordered at file offset `0x3f970`; no code change. |

## 11. Reproduction and limits

The following is sufficient to reproduce the **tree** inventory in a clone containing both snapshot commits. Using the commit IDs avoids ambiguity between version branches and release tags, and a two-tree diff does not require a shared history.

```sh
old=ba9c31044da775113190afd9ec4cfc1724a3258a
new=1eda2e180b2697ed3a9184ac67c79c9ded631c1f
git diff --name-status "$old" "$new"
git diff --ignore-cr-at-eol "$old" "$new" -- lib/firmware/wifi_bcm
git diff "$old" "$new" -- etc/init.d usr/project/fiio_init.sh usr/project/config/ui/set_menu
```

Plaintext image SHA-256 values from the OTA records:

| Image | SHA-256 |
|---|---|
| 2.57 main `xImage` | `1a9484efcb64c391b23910306e867cb628af07e059d0d1ccc13e85269e030ed2` |
| 2.73 main `xImage` | `74c021b70d2f13c15fb0b66f98fef0e26de49b179466fb448b0a21387a6c8153` |
| 2.57 main rootfs | `111e4dd7ee3d7ff91ba7e61181690be7ffd22bd1bbd13ad513f5f015ffb302ae` |
| 2.73 main rootfs | `a6d97396d265c9df9ae7fcedc23df34fd1b1f7da30f2e0100f887380007f0073` |
| Both recovery `xImage` | `9561ccb7ad1bd752eb421509847760a5a88d4ccb49c8a75eb6710b1e9aaf9113` |
| Both recovery rootfs | `73b0f8e834d36c0fae9b23f8832df59195bd0f4252a42a1afe4dd15ce0898780` |

**Not established by these images:** official SDK licensing or API stability, the vendor's exact development toolchain, hardware-tested default volume and DAC channel order, touch orientation across rotations, network availability during an app session, or which optional services will be enabled in a later build. The first useful on-device test is a silent app with both safety defaults left on: verify registration, working directory, screen/input, long-press return, and that uninstall leaves the card directory intact. Test audio separately at a controlled level.
