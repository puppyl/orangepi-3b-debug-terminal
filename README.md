# Orange Pi 3B Debug Terminal

A bootable Armbian Debian 13 ARM64 project for the Orange Pi 3B V1.1.1 with
a 320 × 480 ST7796U panel, GT911 touch and a Qt Widgets LinuxFB application.
The terminal provides LCD patterns, multi-touch tests, CP2102/CH341/FT232
serial access, a NetworkManager WPA2 hotspot, and system diagnostics.

| Profile | Contents |
| --- | --- |
| hardware | LCD, GT911, boot-time kiosk, communications and diagnostics |
| qt-base | Communications, diagnostics and the installed Qt application |
| base | Minimal system, communications and recovery tools |

Use **Actions → Build Complete Armbian Firmware** to build the hardware
or Qt-base image from source. **Build firmware from the official Armbian image**
is also available for a hardware candidate with a locked upstream bootloader and kernel.
Release files include the compressed image, its SHA-256 and
a build and test report. The standalone Qt workflow builds an ARM64 Deb.

Current releases are candidates until the V1.1.1 board passes the acceptance
checklist. The display uses a minimal datasheet initialization sequence while
the display manufacturer's settings are being identified.

[Hardware and adapter wiring](docs/HARDWARE.md) · [Build](docs/BUILD.md) · [Deploy and recover](docs/DEPLOY.md) · [Hardware acceptance](docs/TEST.md) · [Known issues](docs/KNOWN_ISSUES.md)
