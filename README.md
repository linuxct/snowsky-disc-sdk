# SNOWSKY DISC SDK

Unofficial C SDK reverse engineered from stock firmware 2.73. Tested under QEMU, not on a physical DISC.

## Install an app

1. [Download the examples](https://github.com/linuxct/snowsky-disc-sdk/releases/latest/download/snowsky-disc-sdk-2.73.zip) and extract the ZIP.
2. Copy `card/HelloWorld` or `card/DiscInfo` to your microSD card.
3. Open the folder in the DISC's file browser, install the app and launch it from the home screen.

Leave the folder on the card. The DISC registers the executable's path rather than copying it. Launching an app stops music playback. Hold Power to return to the stock UI.

## Build on Linux

```sh
# Debian / Ubuntu
sudo apt install make clang lld curl coreutils ca-certificates
make
```

`make` downloads and verifies the required firmware libraries, then builds both apps under `card/`. To use an extracted 2.73 filesystem instead, run `make ROOTFS=/path/to/rootfs`.

- [Hello World](hello/main.c) (`make hello`) draws text and exits after five seconds. Its [app.json](hello/app.json) shows the two required fields.
- [Disc Info](example/main.c) (`make info`) reads battery voltage, temperature, backlight brightness and button presses using [disc_hw.h](include/disc_hw.h).

See the [firmware analysis](SNOWSKY_DISC_2.73_vs_2.57.md) for the full manifest format, launch process and hardware API.
