# Known issues and open verification

- The ST7796U module's interface straps and supplier initialization are
  unavailable. The release uses the ST7796U datasheet candidate and the wired
  separate DC signal. Confirm color order, inversion and operating stability
  on the panel.
- The backlight drives GPIO4_A3 using 1 kHz software PWM. Confirm polarity and
  timing at the module input.
- The GT911 driver reads its original hardware configuration. Validate axes,
  interrupt behavior and multi-touch on the actual touch module.
- The UWE5622 driver implements AP operations. End-to-end WPA2 association,
  DHCP and radio stability require the V1.1.1 board.
- TF/eMMC boot, headless recovery and performance comparisons between fbdev
  and DRM dumb buffers require a board run.
