# Deployment and recovery

Download the image and its adjacent `.sha256` file from the same GitHub
pre-release. On Windows, verify the image with PowerShell and compare the
resulting hash against the release checksum.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath 'C:\path\to\OrangePi3B-image.img.xz'
```

Write the image to a TF card using an image writer with XZ support. Select the
TF card as the destination. Power off the board before connecting the modules
or inserting the card. For the first boot, use the dedicated board debug UART
with a 3.3 V USB UART adapter, 1500000 baud, 8N1 and no flow control. Cross TX
and RX, join ground and leave the adapter power wire disconnected. At the
device's enrollment prompt, set the `opiadmin` password. Ethernet DHCP then
allows an SSH connection to that account. The board generates its own SSH
host keys.

After TF boot and recovery access are confirmed, an eMMC-equipped board can
be tested with `sudo armbian-install`, provided the utility offers the board's
eMMC target. Back up the target eMMC before selecting it. The installer writes
that storage. Validate eMMC boot after removing the TF card.

## Hotspot

On the touch UI, go to **Wi-Fi Hotspot**, save the SSID, unique WPA2 password
and launch preference, then start it. Ethernet DHCP or the debug serial
console provides another way to provision the hotspot.

```bash
sudo opi-hotspot setup
sudo opi-hotspot start
sudo opi-hotspot status
```

The default SSID is `OPi-3B`. NetworkManager provides DHCP and local access at
`192.168.50.1/24`. With an Ethernet uplink, the NetworkManager shared connection
may also route Internet traffic.

## Update the app or recover the display

Download the ARM64 Deb and verify the checksum. Copy it to the board and
install it over SSH with `sudo apt install ./opi-terminal_0.1.0-1_arm64.deb`.
The package manages the service and the platform launcher. For GUI recovery,
use `sudo systemctl stop opi-terminal` and `sudo systemctl restart opi-terminal`.
For an A/B LinuxFB comparison, edit `/etc/opi-terminal/display.env` to set
`OPI_QT_BACKEND=fbdev` or `OPI_QT_BACKEND=drm` and restart. The DRM configuration
uses the discovered SPI panel card through Qt's KMS device selection.

Use `sudo opi-diagnostics` over SSH to collect the board, kernel, relevant
devices and service diagnostics. For a file, run
`sudo opi-diagnostics > opi-diagnostics.txt`.
