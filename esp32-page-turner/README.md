# ESP32 page turner (Seeed Studio XIAO ESP32-C3)

A replacement controller for the 3-key case. The original nice!nano clone's
radio packets are never received by the Kobo Clara Colour (see
`../CHANGELOG.md`), so this board uses Espressif's radio and Bluetooth
software instead. It shows up as a Bluetooth keyboard called **Page Turner**.

| Key | Pin | Sends |
|---|---|---|
| Left | D1 (GPIO3) | Left arrow: previous page |
| Middle | D2 (GPIO4) | Right arrow: next page (second button) |
| Right | D4 (GPIO6) | Right arrow: next page (does not wake it from sleep) |

- **Hold all three keys for 2 s:** forget all paired devices.
- **After 10 minutes with no key press:** deep sleep. The left or middle key
  wakes it, and that press is sent once the Kobo reconnects (about 1–2 s).
  The right key (D4) can't wake the ESP32-C3, which only wakes on GPIO0–5.
- To change what a key sends or the sleep time, edit the settings at the top
  of `src/main.cpp`.

## Wiring
- Each key switch: one leg to its pin (D1, D2 or D4), the other leg to **GND**.
- Battery: **+** through the slide switch to the **BAT+** pad on the back of
  the board, and **−** to **BAT−**. The board charges the battery over USB-C.

## Flashing (no software to install)
1. Download **esp32-page-turner-firmware** from the latest *Build ESP32 page
   turner* run in the repo's Actions tab, and unzip it.
2. Plug the XIAO into your PC by USB-C. Open
   https://espressif.github.io/esptool-js/ in **Chrome or Edge**.
3. Click **Connect** and choose the XIAO's serial port, "USB JTAG/serial
   debug unit".
   If it won't connect, hold the **B** (boot) button, tap **R** (reset), then
   release **B** and try again.
4. Under Program, set the **Flash Address** to `0x0`, choose
   `page-turner-xiao-esp32c3-merged.bin`, and click **Program**.
5. When it finishes, tap **R** to restart the board.

## Building locally
```
pip install platformio
cd esp32-page-turner
pio run              # output in .pio/build/xiao_esp32c3/
pio run -t upload    # flash over USB
```
