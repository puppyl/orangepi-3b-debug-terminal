# Orange Pi 3B Debug Terminal

Armbian Debian 13 arm64 firmware for the Orange Pi 3B V1.1.1. The base
pre-release covers Ethernet, SSH and kernel driver bring-up. The SPI display
and GT911 remain disabled until the actual wiring and module parameters are
confirmed. All compilation runs on standard GitHub-hosted runners.

## Base image

Open **Actions → Build Armbian Base Image** or download the corresponding
pre-release from **Releases**. Verify the SHA-256 before writing the compressed
image to a TF card with an image writer that supports XZ. Start with TF; once
TF boot is confirmed, use the Armbian installer for supported eMMC installation.

On the first boot, connect a 3.3 V USB-UART adapter to the board's dedicated
debug connector (1500000 8N1, cross TX/RX, common GND, no power lead). Set the
password when the UART prompts for the `opiadmin` account. Connect Ethernet
and find the IP in the DHCP lease table. Log in as `opiadmin` over SSH. The
image stores a locked root password and receives its administrator password at
deployment.

Static image verification is recorded in the build artifact and pre-release.
Boot, Ethernet, SSH, USB serial and Wi-Fi AP need V1.1.1 hardware acceptance.
