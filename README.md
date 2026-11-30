# Kobo page turner (3-key Bluetooth remote)

A small 3-key Bluetooth page turner for a **Kobo Clara Colour**, built in the
[vostoklabs 3-key mini numpad](https://github.com/vostoklabs/Mini-numpad-3key)
case.

## What's here

| Folder | What it is |
|---|---|
| [`esp32-page-turner/`](esp32-page-turner/) | **The working firmware** for a Seeed Studio XIAO ESP32-C3, with wiring and flashing instructions |
| [`CHANGELOG.md`](CHANGELOG.md) | Why the original nice!nano clone never worked with the Kobo, and how that was established |
| [`kobo-bt-dump/`](kobo-bt-dump/) | Kobo diagnostic tools (NickelMenu scripts): Bluetooth scan dump, stack probe, HCI radio log |
| `boards/`, `config/`, `build.yaml`, `zmk-patches/` | The original ZMK firmware config for the nRF52840 (nice!nano clone) board, kept for reference |

## Using it

1. Flash the XIAO following [`esp32-page-turner/README.md`](esp32-page-turner/README.md).
2. Switch the remote on. On the Kobo, open Settings → Bluetooth and pair
   **Page Turner**.
3. Left key = previous page. Middle and right keys = next page.
   Hold all three keys for 2 s to forget pairings.

## Builds

GitHub Actions builds both firmwares on every push:
- **Build ESP32 page turner:** the XIAO firmware (`esp32-page-turner-firmware`).
- **Build ZMK firmware:** the original nRF52840 / ZMK firmware, with the Kobo
  test variants.
