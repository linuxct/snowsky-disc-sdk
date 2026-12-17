# Unofficial SNOWSKY DISC SDK · firmware 2.73

Build native apps for the stock SNOWSKY DISC and launch them from the microSD card. This is a community reconstruction from the [2.73 firmware](https://github.com/linuxct/snowsky-disc-firmware-archive/tree/1eda2e180b2697ed3a9184ac67c79c9ded631c1f), not FiiO's SDK or an OS update.

**[Download the SDK and both prebuilt apps](https://github.com/linuxct/snowsky-disc-sdk/releases/latest/download/snowsky-disc-sdk-2.73.zip)** · [Build from source](#build-on-linux) · [Firmware analysis](SNOWSKY_DISC_2.73_vs_2.57.md)

| [Hello World](hello/main.c) | [Disc Info](example/main.c) |
| --- | --- |
| ![Hello World preview](previews/hello.png) | ![Disc Info preview with sample readings](previews/info.png) |
| The smallest example: draw text, wait five seconds and return to stock. | Read battery telemetry, brightness and buttons through [`libdisc_hw.so.1`](include/disc_hw.h). |

Both MIPS binaries rendered these previews under QEMU with the 2.73 runtime. **Not tested on a physical DISC.** Disc Info uses sample values only with `--preview`. Neither example plays audio or changes system settings.

## Try the prebuilt apps

Use **`snowsky-disc-sdk-2.73.zip`** from [Releases](https://github.com/linuxct/snowsky-disc-sdk/releases). GitHub's automatic “Source code” archives and a Git clone do not contain the `card` directory until you build it.

1. Stop playback. Extract the ZIP on a computer. **Do not flash it or feed it to the firmware updater.** Copy the entire `card/HelloWorld` or `card/DiscInfo` folder to your microSD card. Keep the executable beside `app.json`. If your filesystem tracks Unix permissions, preserve the executable bit.
2. On stock 2.73, browse to that folder with the DISC's file browser. Look for the install option and confirm. Open `hello` or `Disc Info` from the home screen. Only install native programs you trust.
3. Hello World exits on its own. Disc Info shows a snapshot of battery voltage, battery temperature and backlight percentage, **not battery percentage**. Dashes mean unavailable. Press Play to exit, or either volume key to flip the display 180°. It exits after about 20 seconds, or 5 seconds if the key device couldn't be opened. Both keep the firmware's long-press Power exit and charging management enabled.
4. App management removes the launcher entry but leaves the files on the card. Reinstall after changing the manifest. Moving the executable changes the registered path.

The stock UI **and** player stop while an app is running. On exit, the firmware starts them again. Do not rely on continued music playback, Bluetooth or Wi-Fi management. If the launcher returns immediately, check firmware version, card mount/executable permissions and file names first. The firmware app-session log is `/usr/data/fiio/log/process_failed.txt`.

## Build on Linux

Tools: GNU Make, Clang with a MIPS backend, LLVM LLD (`ld.lld`), curl and `sha256sum`. On Debian/Ubuntu the corresponding packages are `make clang lld curl coreutils ca-certificates`. From this folder:

```sh
make clean
make hello       # produces card/HelloWorld/{hello,app.json}
make info        # produces card/DiscInfo/{discinfo,app.json,icon.png}
```

`make` builds both. The first build fetches the required link inputs from the [firmware archive](https://github.com/linuxct/snowsky-disc-firmware-archive) at a pinned commit and verifies SHA-256 before use. `make hello` only needs libc. If you already have the exact 2.73 rootfs extracted, use `make ROOTFS=/absolute/path/to/rootfs` instead. To change the input source, run `make clean` first. The device supplies its own runtime libraries. No FiiO libraries need to be copied to the card.

### Make it yours

- Change the text in `hello/main.c` and run `make hello`. `screen_text(center_x, top_y, scale, rgb, text)` draws uppercase 5×7 ASCII letters and digits, centered horizontally. Use `screen_show(0)` instead of `screen_show(1)` if your unit is upside down. `display.c` is a small example renderer for 360×360 16/32-bit Linux framebuffers, **not a FiiO API**. It uses the active page, stride, offsets and color fields. It is for still screens, not a vsynced animation loop.
- To distribute a new app, copy the output to a different folder, rename the binary, and change `executable` in that folder's manifest to match. Add `"name": "My app"` for a different launcher label. No specific parent folder is required. Don't put a path or arguments in `executable`.
- [hello/app.json](hello/app.json) is the smallest manifest. [example/app.json](example/app.json) shows all seven recognized fields. The manifest must fit in 4,096 bytes. Use 1–127 ASCII letters, numbers, dots, underscores or hyphens for the executable basename (not `.` or `..`). Name is limited to 127 bytes. Icon is an optional sibling `.png`, up to 180×180 and 256 KiB. No symlinks. `power_manage` and `long_press_exit` take strings `"y"`/`"n"`, not booleans. Both default to `"y"`.
- To call hardware functions, start from `example/main.c` and `make info`. [include/disc_hw.h](include/disc_hw.h) declares all 18 exports with inferred types. `audio_mode` defaults to `"self"` (also right for no audio). `"managed"` sets up 48 kHz stereo output before launch, but your app must still send PCM. **Opening the DAC through the hardware API unmutes it.** Test at a controlled level.
- This is a minimal C build, not a complete sysroot. `start.S` calls the DISC's glibc entry point; no C++ constructors or full development headers are provided. For larger projects use a compatible MIPS32r2 little-endian O32 hard-float FP64 NaN2008 toolchain and sysroot, with `/lib/ld-linux-mipsn8.so.1`. The versioned hardware library can be linked with `-l:libdisc_hw.so.1`.

## Optional preview without a player

Use `qemu-mipsel-static` (or `qemu-mipsel`) with a **complete extracted 2.73 rootfs** including the loader, libc, TinyALSA and their symlinks. `--preview` is an example-only command-line option, not a launcher feature. It emits a PPM image to stdout and does not open the display or sensors.

```sh
ROOTFS=/absolute/path/to/rootfs
qemu-mipsel-static -cpu P5600 -L "$ROOTFS" card/HelloWorld/hello --preview > hello.ppm
qemu-mipsel-static -cpu P5600 -L "$ROOTFS" card/DiscInfo/discinfo --preview > info.ppm
```

See the [technical comparison](SNOWSKY_DISC_2.73_vs_2.57.md), especially sections 2–4, for parser rules, process lifecycle, audio caveats and the reconstructed ABI. The firmware is the reference if it differs from this kit.
