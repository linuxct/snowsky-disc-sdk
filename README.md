# SNOWSKY DISC SDK

Unofficial C SDK reverse engineered from stock firmware 2.73. Tested under QEMU, not on a physical DISC.

## Install Hello World

1. [Download the SDK](https://github.com/linuxct/snowsky-disc-sdk/releases/latest/download/snowsky-disc-sdk-2.73.zip) and extract the ZIP.
2. Copy `card/disc-hello-world-applet` to your microSD card.
3. Open the folder in the DISC's file browser, install the app and launch it from the home screen.

Leave the folder on the card. The DISC registers the executable's path rather than copying it. Launching an app stops music playback. Hold Power to return to the stock UI.

## Build on Linux

```sh
# Debian / Ubuntu
sudo apt install make clang lld curl coreutils ca-certificates
make
```

`make` downloads and verifies the firmware's libc, then builds [Hello World](disc-hello-world-applet/main.c) under `card/disc-hello-world-applet/`. To use an extracted 2.73 filesystem instead, run `make ROOTFS=/path/to/rootfs`.

The [manifest](disc-hello-world-applet/app.json) uses only the two required fields. The app draws text and exits after five seconds.

[Device Info](https://github.com/linuxct/snowsky-disc-device-info-applet) is now a separate app. It uses [disc_hw.h](include/disc_hw.h) for battery readings and volume-button navigation.

See the [firmware analysis](SNOWSKY_DISC_2.73_vs_2.57.md) for the full manifest format, launch process and hardware API.
