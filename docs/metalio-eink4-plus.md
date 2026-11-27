---
title: Metalio E-Ink 4 Plus
nav_order: 15.5
---

# Metalio E-Ink 4 Plus

Experimental support for the Metalio E-Ink 4 Plus: ESP32-S31, 16 MB flash, 16 MB PSRAM, a 4.7" 1216×684 panel driven without a controller, FT6336U touch, warm and cool frontlight and a 4-bit microSD slot.

This is **not** the Metalio E-Ink 4 (ESP32-S3, 800×480). The two share a name and nothing else, and a build for one does not run on the other.

## Where it comes from

The board support is CrossPoint Reader's unmerged `feat-metalio-eink4plus` branch (its pull request 4277) and the FreeInk SDK revision that branch pins (the SDK's pull request 166), re-applied by hand to CrossInk. CrossPoint's authors tried their branch on a physical unit. **This port has not run on a device yet.** It builds, the other boards still build, and it has been read against the original line by line, and that is all.

What the port brings over:

- the board itself: panel, touch, keys, frontlight, battery gauge, clock, SD card, USB drive, power-off;
- UI scaling: the interface is laid out in the same units as on the other readers and drawn 1.5 times larger, with text and many icons drawn at the panel's own resolution;
- the gray UI: outside books, text, icons and rounded corners are drawn with two extra gray levels on their edges;
- 16-level images on the sleep screen.

## What is different from the other CrossInk readers

- **Interface font.** Menus use Ubuntu at 12, 15 and 18 pt, the faces CrossPoint ships for this board, instead of CrossInk's Inter. Book fonts are unchanged.
- **Reading text size.** A given point size is physically smaller than on an X4 Pro, because the panel is denser. Pick a larger size.
- **Keys.** There are no front buttons. The volume keys and the bezel's previous and next keys turn pages; the bezel's home key and the touchscreen do the rest. BOOT is Confirm.
- **Sleep is power-off.** Sleeping cuts power, and the power key starts the reader again from cold. The screen is cleared at every start, so there is a white screen for a moment before the book comes back.
- **Reader menus are black and white.** The chapter list, the reader drawer, bookmarks and the other screens opened from a book are drawn without the gray edge levels the rest of the interface has.

## Known gaps

- Not tried on hardware (see above).
- No BLE page turner and no haptics: CrossInk has neither.
- Light sleep is not used; the SDK notes say it corrupts the frame buffers on this chip for now.
- Going from a book straight to the Library or the File Browser uses a fast refresh, which can leave a faint trace of the page. Going through Home refreshes cleanly.
- Icons CrossPoint has no large artwork for are enlarged from the small ones and look softer than their neighbours.
- A custom boot image should be 684×1216 or smaller.
- The Home screen re-reads the cover on every redraw, and unlocking Quick Lock repaints the whole screen: the snapshots those two use are larger than CrossInk allows for here. Slower, not wrong.
- The serial tool for tuning gray levels (`scripts/gray16_tune.py`, `docs/gray16-tuning.md`) is included but not connected to the serial command parser.

## Building

The ESP32-S31 needs a newer toolchain than the other boards: pioarduino platform 61.04.00-RC1 and PlatformIO Core 6.2 or later. The display driver is a nested submodule, so fetch submodules recursively.

```sh
git submodule update --init --recursive
pio run -e metalio_eink4_plus
```

The build writes `firmware.factory.bin` (bootloader, partition table and firmware, for flash offset 0x0) and `firmware.bin` (firmware alone, for offset 0x10000) to `.pio/build/metalio_eink4_plus/`.

## Flashing

- **The first flash must include the bootloader.** The bootloader has to be built by the same ESP-IDF as the firmware; with another one the panel does not come up. `pio run -e metalio_eink4_plus -t upload` writes everything, and so does writing `firmware.factory.bin` at offset 0x0.
- Later updates can use the firmware alone, including the SD card firmware update.
- **Read the whole flash out first and keep it.** This replaces the factory bootloader, and no factory image is published for this reader:

  ```sh
  esptool --chip esp32s31 read-flash 0x0 0x1000000 metalio-factory.bin
  ```

  Read it twice and compare the two files. If the reader refuses the read, there is no way back to the factory firmware.
- The image is built for QIO flash mode, the only one the S31 Arduino libraries provide. If it does not start, the board's flash wiring may not support it.
