import json
from pathlib import Path
import subprocess
import sys


dtb, report = sys.argv[1:]
resolved = json.loads(Path(report).read_text())


def fdt(node, prop, kind="s", optional=False):
    result = subprocess.run(["fdtget", "-t", kind, dtb, node, prop],
                            capture_output=True, text=True, check=False)
    if result.returncode:
        if optional:
            return ""
        raise SystemExit(result.stderr)
    return result.stdout.strip()


def children(node):
    return subprocess.check_output(["fdtget", "-l", dtb, node], text=True).splitlines()


def active(node):
    return fdt(node, "status", optional=True) in {"", "okay", "ok"}


spi = fdt("/__symbols__", "spi3")
i2c = fdt("/__symbols__", f"i2c{resolved['i2c_controller']}")
cs = resolved["chip_select"]
address = resolved["i2c_address"]
panel = f"{spi}/display@{cs:x}"
touch = f"{i2c}/touchscreen@{address:x}"
assert active(spi) and active(i2c) and active(panel) and active(touch)
assert fdt(panel, "compatible").split() == ["sitronix,st7796u", "panel-mipi-dbi-spi"]
assert fdt(touch, "compatible") == "goodix,gt911"
assert int(fdt(panel, "reg", "x"), 16) == cs
assert int(fdt(touch, "reg", "x"), 16) == address
assert int(fdt(panel, "spi-max-frequency", "u")) == resolved["spi_frequency"]
assert int(fdt(i2c, "clock-frequency", "u")) == resolved["i2c_frequency"]
assert int(fdt(f"{panel}/panel-timing", "hactive", "u")) == 320
assert int(fdt(f"{panel}/panel-timing", "vactive", "u")) == 480
assert fdt(panel, "format") == "r5g6b5"
for node, properties in [(panel, ["dc-gpios", "reset-gpios", "backlight"]),
                         (touch, ["interrupt-parent", "interrupts", "reset-gpios", "irq-gpios"])]:
    for prop in properties:
        assert fdt(node, prop, "x"), f"Missing {node} property {prop}"
for bus in (spi, i2c):
    assert fdt(bus, "pinctrl-0", "x")
for bus, device, register in [(spi, panel, cs), (i2c, touch, address)]:
    for child in children(bus):
        node = f"{bus}/{child}"
        reg = fdt(node, "reg", "x", optional=True)
        if node != device and reg and int(reg.split()[0], 16) == register and active(node):
            raise SystemExit(f"Bus address collision at {node}")
if resolved["backlight_control"] == "gpio-pwm":
    assert fdt("/opi-soft-pwm", "compatible") == "pwm-gpio"
    assert fdt("/opi-backlight", "compatible") == "pwm-backlight"
    assert fdt("/opi-backlight", "pwms", "x")
print(f"Checked merged SPI3 CS{cs}, I2C{resolved['i2c_controller']} at 0x{address:02x}, panel and backlight")
