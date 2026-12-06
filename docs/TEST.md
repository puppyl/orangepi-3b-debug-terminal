# Board acceptance checklist

Record the image SHA-256, board and module versions, wiring and measured
conditions for each run. Keep a separate entry for each storage target and
each Qt LinuxFB backend.

| Area | Record |
| --- | --- |
| Boot | TF and eMMC results. Boot with HDMI, keyboard and mouse disconnected. Verify debug UART, wired DHCP, SSH and GUI recovery. |
| ST7796U | Solid black/white/RGB, checkerboard, one-pixel lines, correct MADCTL orientation and colors. Measure actual SCLK and backlight PWM. Capture whether the partial test sends a smaller GRAM update than the full test. |
| GT911 | Verify the I²C address, interrupts, all four corners, drag and five simultaneous contacts. Confirm GT911 evdev state and Qt touch event counts. |
| USB serial | Try CP2102, CH341 and FT232 together and individually. Run numbered or CRC-checked loopback at 115200 and representative higher rates. Record received/lost bytes and reconnect behavior. |
| Wi-Fi AP | Confirm `iw list` AP mode, WPA2 association, DHCP, SSH, local TCP/UDP, stop/start, persistence after reboot and operation with Ethernet unplugged. |
| Stability | Record recovery from a GUI exit, 100 power cycles and 24 h mixed display, touch, UART and network load. |

The app reports Qt paint timing. For physical update rate and damage, capture
SPI CS/SCLK and the GRAM window commands. When needed, correlate the trace
with kernel DRM events. The GitHub tests cover image contents, built drivers,
the overlay, Qt offscreen startup and local logic. Perform this checklist on
the board before considering any public image stable.
