# Orange Pi 3B V1.1.1 hardware

The adapter exchanges the two columns in each header row. Its 1 maps to board 2,
2 maps to board 1, and so on. `config/hardware.yaml` keeps the adapter numbers
while `pin_numbering: adapter_mirrored_pairs` tells the generator to apply the
conversion once. Set `pin_numbering: board` if editing the file with board
physical pin numbers.

| Signal | Adapter pin | Board pin | RK3566 function |
| --- | ---: | ---: | --- |
| LCD SCLK | 24 | 23 | SPI3_CLK_M0 / GPIO4_B3 |
| LCD MOSI | 20 | 19 | SPI3_MOSI_M0 / GPIO4_B2 |
| LCD MISO | 22 | 21 | SPI3_MISO_M0 / GPIO4_B0 |
| LCD CS | 23 | 24 | SPI3_CS0_M0 / GPIO4_A6 |
| LCD DC | 17 | 18 | GPIO4_A1 |
| LCD RESET | 21 | 22 | GPIO4_A4 |
| LCD BL | 15 | 16 | GPIO4_A3, software PWM |
| GT911 SDA | 28 | 27 | I2C3_SDA_M0 / GPIO1_A0 |
| GT911 SCL | 27 | 28 | I2C3_SCL_M0 / GPIO1_A1 |
| GT911 INT | 38 | 37 | GPIO3_D3 |
| GT911 RESET | 37 | 38 | GPIO3_D2 |

The panel active area is 48.96 × 73.44 mm, represented as 49 × 73 mm in the
integer device-tree properties. The attached modules are externally powered.
The RK3566 header wiring uses the board's 3.3 V logic domain. The display
module's interface strap, I/O tolerance, backlight input and internal rails
remain to be checked against the module on the bench.

## ST7796U

The candidate uses the independent DC wire for 8-bit MIPI DBI Type-C option 3,
RGB565, SPI mode 0, 10 MHz and a portrait 320 × 480 active area. The kernel
caps Type-C option 3 read transfers at 2 MHz. At 10 MHz, transmitting 307,200
pixel bytes takes at least 245.76 ms per full screen, or at most 4.07 FPS
before command, scheduling and conversion overhead. The datasheet's 66 ns
write-cycle value is specified with VDDI 1.8 V, VDDA 2.8 V and 25 °C.
The board is configured for a 10 MHz write ceiling until measured on hardware.

The backlight uses the kernel `pwm-gpio` driver with a 1 kHz active-high
candidate on the board's pin 16. Hardware PWM would require a different
physical connection. The kernel reserves the pin for GPIO while testing this
profile. Check the backlight's polarity, duty cycle and waveform with the
module attached.

`hardware/firmware/st7796u/datasheet-candidate.txt` contains a minimal sequence
from the ST7796U command definitions. It sets RGB565 and uses the default
RGB/portrait MADCTL value. The LCD vendor's VCOM, gamma, inversion and panel
power sequence may be required for a particular module. Place the vendor's
permitted initialization in a new text file in that directory. Set
`lcd.init_sequence_file` to it. A line is either `command 3A 55` or
`delay 120` with delay in ms. The script writes the kernel's version-1 firmware
format and a SHA-256 file. The first compatible names the firmware, and the
generic fallback matches the DRM driver. The repository includes a one-entry
binding patch for the project compatible; the driver code is the stock driver.

## GT911

The candidate uses I2C3_M0 at 100 kHz and a 7-bit address of 0x5D. Change the
address to 0x14 if the module requires it. With both reset and INT available,
the Linux driver handles address selection. The driver reads the interrupt
polarity and raw axis bounds from the GT911 configuration with the defaults
in this project. Use the YAML inversion/swap flags only after testing the
four corners. I2C4_M0 shares physical pins 19 and 23 with SPI3_M0.

[Orange Pi 3B user manual](https://manuals.plus/m/711af093936e390e92d3899b2b13975b8ded4ba756c514921057a861d3e35e4e.pdf) · [ST7796U V1.0](https://focuslcds.com/wp-content/uploads/Drivers/ST7796U.pdf) · [GT911 programming guide](https://www.topwaydisplay.com/sites/default/files/2025-05/GT911.pdf)
