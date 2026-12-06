#!/usr/bin/env python3
"""Validate physical header assignments and generate the Orange Pi 3B overlay."""
import argparse
import copy
import hashlib
import ipaddress
import json
from pathlib import Path
import re
import sys

import yaml

ROOT = Path(__file__).resolve().parents[1]
# GPIO bank, line number within bank. Reserved UART2 pins 8/10 are omitted.
GPIO = {
    3: (4, 12), 5: (4, 13), 7: (4, 19), 11: (3, 22), 12: (3, 23),
    13: (4, 0), 15: (4, 2), 16: (4, 3), 18: (4, 1), 19: (4, 10),
    21: (4, 8), 22: (4, 4), 23: (4, 11), 24: (4, 6), 26: (4, 7),
    27: (1, 0), 28: (1, 1), 29: (4, 5), 31: (3, 28), 32: (4, 16),
    33: (3, 31), 35: (3, 24), 36: (3, 29), 37: (3, 27), 38: (3, 26),
    40: (3, 25),
}
POWER = {1: 3.3, 17: 3.3, 2: 5, 4: 5}
GROUND = {6, 9, 14, 20, 25, 30, 34, 39}
I2C = {(3, 5): (2, "i2c2m1_xfer"), (27, 28): (3, "i2c3m0_xfer"),
       (19, 23): (4, "i2c4m0_xfer")}
PWM = {7: (15, "pwm15m1_pins"), 32: (11, "pwm11m1_pins")}
IRQ = {"auto": 0, "rising": 1, "falling": 2, "level-high": 4, "level-low": 8}
COMPATIBLE = "sitronix,st7796u"


def normalize_pins(data):
    scheme = data.get("pin_numbering", "board")
    if scheme not in {"board", "adapter_mirrored_pairs"}:
        raise ValueError("pin_numbering must be board or adapter_mirrored_pairs")
    normalized = copy.deepcopy(data)
    if scheme == "adapter_mirrored_pairs":
        for component in ("lcd", "touchscreen"):
            for signal_name, pin in data[component]["pins"].items():
                if type(pin) is int and 1 <= pin <= 40:
                    normalized[component]["pins"][signal_name] = ((pin - 1) ^ 1) + 1
    return normalized


def firmware(relative_path):
    path = (ROOT / relative_path).resolve()
    if not path.is_relative_to(ROOT / "hardware" / "firmware" / "st7796u") or not path.is_file():
        raise ValueError("LCD initialization must be a source file in hardware/firmware/st7796u/")
    out = bytearray(b"MIPI DBI" + b"\x00" * 7 + b"\x01")
    commands = []
    for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        words = line.split("#", 1)[0].split()
        if not words:
            continue
        if words[0] == "delay" and len(words) == 2 and words[1].isdigit():
            delay = int(words[1])
            if not 1 <= delay <= 5000:
                raise ValueError(f"Line {lineno}: delay must be 1–5000 ms")
            while delay > 0:
                chunk = min(delay, 255)
                out.extend([0, 1, chunk])
                delay -= chunk
        elif words[0] == "command" and len(words) <= 257 and len(words) > 1 and all(
            re.fullmatch(r"[a-fA-F0-9]{2}", word) for word in words[1:]
        ):
            code, *params = map(lambda word: int(word, 16), words[1:])
            if code in {0x2A, 0x2B, 0x2C, 0x3C}:
                raise ValueError(f"Line {lineno}: DRM owns GRAM addressing and pixel writes")
            commands.append((code, params))
            out.extend([code, len(params), *params])
        else:
            raise ValueError(f"Line {lineno}: invalid LCD initialization command")
    formats = [params for code, params in commands if code == 0x3A]
    if formats != [[0x55]] or not all(any(code == needed for code, _ in commands)
                                      for needed in (0x11, 0x29, 0x36)):
        raise ValueError("LCD init requires sleep-out, MADCTL, RGB565 (3A 55) and display-on")
    return bytes(out)


def validate(data):
    errors = []
    lcd, touch = data["lcd"], data["touchscreen"]
    if data["board"] != dict(model="orangepi3b", revision="1.1.1", soc="rk3566", architecture="arm64"):
        errors.append("Only Orange Pi 3B V1.1.1 is covered by this header map")
    hotspot = data["wifi"]["hotspot"]
    if not isinstance(hotspot["ssid"], str) or not 1 <= len(hotspot["ssid"].encode()) <= 32 or not hotspot["ssid"].isprintable():
        errors.append("Hotspot SSID must be 1–32 UTF-8 bytes and printable")
    try:
        address = ipaddress.IPv4Interface(hotspot["ipv4_address"])
        if not address.is_private or address.network.prefixlen != 24 or address.ip in {
            address.network.network_address, address.network.broadcast_address
        }:
            raise ValueError("Expected a private /24 host address")
    except (TypeError, ValueError):
        errors.append("Hotspot requires a private IPv4 /24 host address")
    if hotspot["band"] != "2.4GHz" or hotspot["security"] != "wpa2-psk" or hotspot["dhcp"] is not True:
        errors.append("Hotspot requires 2.4 GHz WPA2-PSK and DHCP")
    if type(hotspot["autostart"]) is not bool:
        errors.append("Hotspot autostart must be a Boolean")
    if hotspot.get("password") is not None:
        errors.append("Remove the hotspot password. Provision it on the device.")
    if data["gui"]["backend"] not in {"auto", "fbdev", "drm"}:
        errors.append("The LinuxFB backend must be auto, fbdev or drm")
    occupied = {}
    for label, component in (("LCD", lcd), ("GT911", touch)):
        if not component["enabled"]:
            continue
        if component["wiring_confirmed"] is not True:
            errors.append(f"{label} wiring needs confirmation")
        if component["power"] not in {"external", "header"}:
            errors.append(f"{label} power must be external or header")
        for signal, pin in component["pins"].items():
            if signal in {"vcc", "gnd"} and component["power"] == "external" and pin is None:
                continue
            if signal == "miso" and pin is None:
                continue
            valid = POWER if signal == "vcc" else GROUND if signal == "gnd" else GPIO
            if type(pin) is not int or pin not in valid:
                errors.append(f"{label} {signal}: invalid or missing physical header pin {pin}")
                continue
            if signal in {"vcc", "gnd"}:
                if signal == "vcc" and POWER[pin] != component["supply_voltage"]:
                    errors.append(f"{label} VCC is on a {POWER[pin]} V pin")
                continue
            if pin in occupied:
                errors.append(f"Physical pin {pin} is shared by {occupied[pin]} and {label} {signal}")
            occupied[pin] = f"{label} {signal}"
        if component["io_voltage"] not in {3.3, None}:
            errors.append(f"{label} header-side logic must be 3.3 V")
        if component["reset_active_level"] != "low":
            errors.append(f"{label} requires a confirmed active-low reset")
    if not lcd["enabled"] or not touch["enabled"]:
        errors.append("The complete hardware profile requires both LCD and GT911")
    if lcd["controller"] != "st7796u" or (lcd["width"], lcd["height"]) != (320, 480):
        errors.append("LCD must be an ST7796U 320x480 panel")
    wires = lcd["pins"]
    if (wires["sclk"], wires["mosi"]) != (23, 19) or wires["cs"] not in {24, 26}:
        errors.append("SPI3_M0 requires SCLK 23, MOSI 19, and CS0 24 or CS1 26")
    if wires["miso"] is not None and wires["miso"] != 21:
        errors.append("SPI3_M0 MISO uses physical pin 21, or null for write-only")
    if lcd["interface"] != "4-wire" or lcd["spi_mode"] != 0 or lcd["rotation"] != 0 or lcd["pixel_format"] != "rgb565":
        errors.append("Select confirmed 4-wire SPI with DC, mode 0, RGB565 and portrait rotation 0")
    hz_limit = 15000000  # DRM caps Type-C option 3 reads independently at 2 MHz.
    if type(lcd["spi_frequency"]) is not int or not 100000 <= lcd["spi_frequency"] <= hz_limit:
        errors.append(f"LCD SPI frequency must be 100 kHz–{hz_limit} Hz for this wiring")
    if any(type(lcd[key]) not in {int, float} or not 1 <= lcd[key] <= 500 for key in ("width_mm", "height_mm")):
        errors.append("LCD active width_mm and height_mm are required")
    if lcd["backlight_control"] == "pwm":
        hz = lcd["pwm_frequency"]
        if wires["backlight"] not in PWM or type(hz) is not int or not 100 <= hz <= 100000:
            errors.append("PWM backlight needs pin 7 (PWM15) or 32 (PWM11) and a confirmed frequency")
    elif lcd["backlight_control"] == "gpio-pwm":
        hz = lcd["pwm_frequency"]
        if type(hz) is not int or not 100 <= hz <= 4000:
            errors.append("GPIO software PWM requires a 100–4000 Hz backlight setting")
    elif lcd["backlight_control"] != "gpio":
        errors.append("Select gpio, gpio-pwm or pwm for backlight_control")
    if lcd["backlight_active_level"] not in {"high", "low"}:
        errors.append("Backlight polarity must be high or low")
    bus = (touch["pins"]["sda"], touch["pins"]["scl"])
    if bus not in I2C:
        errors.append("I2C SDA/SCL must be 3/5 or 27/28 for simultaneous LCD operation")
    if bus == (19, 23):
        errors.append("I2C4_M0 and SPI3_M0 share physical pins 19 and 23")
    if touch["controller"] != "gt911" or touch["i2c_address"] not in {0x5D, 0x14}:
        errors.append("GT911 address must be 0x5d or 0x14")
    if type(touch["i2c_frequency"]) is not int or not 10000 <= touch["i2c_frequency"] <= 400000:
        errors.append("GT911 I2C frequency must be 10–400 kHz")
    if touch["interrupt_trigger"] not in IRQ:
        errors.append("GT911 interrupt trigger must be obtained from the module configuration")
    if (touch["display_width"], touch["display_height"], touch["max_touch_points"]) != (320, 480, 5):
        errors.append("GT911 must target the 320x480 panel and support up to five contacts")
    raw = [touch["raw_width"], touch["raw_height"]]
    if raw != [None, None] and any(type(axis) is not int or not 2 <= axis <= 65536 for axis in raw):
        errors.append("Specify both GT911 raw axis sizes or let the driver read them from the module")
    for field in ("inverted_x", "inverted_y", "swapped_xy"):
        if type(touch[field]) is not bool:
            errors.append(f"GT911 {field} must be a Boolean")
    try:
        firmware(lcd["init_sequence_file"])
    except (OSError, TypeError, ValueError) as error:
        errors.append(f"LCD firmware: {error}")
    return errors


def signal(pin, flags):
    bank, line = GPIO[pin]
    return f"<&gpio{bank} {line} {flags}>"


def rail(label, volts):
    uv = round(volts * 1000000)
    return f"""        {label}: regulator-{label.replace('_', '-')} {{
            compatible = "regulator-fixed";
            regulator-name = "{label}";
            regulator-min-microvolt = <{uv}>;
            regulator-max-microvolt = <{uv}>;
            regulator-always-on;
        }};"""


def generate(config, output):
    lcd, touch = config["lcd"], config["touchscreen"]
    pins, tpin = lcd["pins"], touch["pins"]
    mode, pinmux = I2C[tpin["sda"], tpin["scl"]]
    chip_select = 0 if pins["cs"] == 24 else 1
    polarity = int(lcd["backlight_active_level"] == "low")
    pwm_provider = ""
    lcd_power = rail("opi_lcd_power", lcd["supply_voltage"]) if lcd["power"] == "header" else ""
    lcd_power_ref = "power-supply = <&opi_lcd_power>;" if lcd_power else ""
    fixed_vio = rail("opi_logic", 3.3) if any(component["power"] == "header" for component in (lcd, touch)) else ""
    lcd_vio = "io-supply = <&opi_logic>;" if lcd["power"] == "header" else ""
    touch_vio = "VDDIO-supply = <&opi_logic>;" if touch["power"] == "header" else ""
    if lcd["backlight_control"] == "pwm":
        pwm, pwm_pins = PWM[pins["backlight"]]
        backlight = f"""compatible = "pwm-backlight";
            pwms = <&pwm{pwm} 0 {round(1000000000 / lcd["pwm_frequency"])} {polarity}>;
            brightness-levels = <0 12 30 65 128 190 255>;
            default-brightness-level = <5>;"""
        pwm_overlay = f"""&pwm{pwm} {{
    pinctrl-names = "default";
    pinctrl-0 = <&{pwm_pins}>;
    status = "okay";
}};"""
    elif lcd["backlight_control"] == "gpio-pwm":
        pwm_provider = f"""        opi_soft_pwm: opi-soft-pwm {{
            compatible = "pwm-gpio";
            #pwm-cells = <3>;
            gpios = {signal(pins["backlight"], 0)};
        }};"""
        backlight = f"""compatible = "pwm-backlight";
            pwms = <&opi_soft_pwm 0 {round(1000000000 / lcd["pwm_frequency"])} {polarity}>;
            brightness-levels = <0 12 30 65 128 190 255>;
            default-brightness-level = <5>;"""
        pwm_overlay = ""
    else:
        backlight = f"""compatible = "gpio-backlight";
            gpios = {signal(pins["backlight"], polarity)};
            default-on;"""
        pwm_overlay = ""
    # The write-only group leaves pin 21 available to the reset GPIO.
    backlight_supply = lcd_power_ref if lcd["backlight_control"] != "gpio" else ""
    spi_pins = "spi3m0_pins" if pins["miso"] is not None else "opi_spi_tx"
    write_only = "write-only;" if pins["miso"] is None else ""
    axes = []
    for axis in ("x", "y"):
        size = touch["raw_width" if axis == "x" else "raw_height"]
        if size is not None:
            axes.append(f"touchscreen-size-{axis} = <{size}>;")
        if touch[f"inverted_{axis}"]:
            axes.append(f"touchscreen-inverted-{axis};")
    if touch["swapped_xy"]:
        axes.append("touchscreen-swapped-x-y;")
    irq_bank, irq_line = GPIO[tpin["interrupt"]]
    overlay = f'''/dts-v1/;
/plugin/;

&{{/}} {{
{lcd_power}
{fixed_vio}
{pwm_provider}
        opi_backlight: opi-backlight {{
            {backlight}
            {backlight_supply}
        }};
}};

&pinctrl {{
    opi-spi {{
        opi_spi_tx: opi-spi-tx {{
            rockchip,pins = <4 11 4 &pcfg_pull_none>, <4 10 4 &pcfg_pull_none>;
        }};
    }};
}};

{pwm_overlay}

&spi3 {{
    #address-cells = <1>;
    #size-cells = <0>;
    status = "okay";
    pinctrl-names = "default";
    pinctrl-0 = <&{spi_pins} &spi3m0_cs{chip_select}>;

    display@{chip_select} {{
        compatible = "{COMPATIBLE}", "panel-mipi-dbi-spi";
        reg = <{chip_select}>;
        spi-max-frequency = <{lcd["spi_frequency"]}>;
        dc-gpios = {signal(pins["dc"], 0)};
        reset-gpios = {signal(pins["reset"], 1)};
        backlight = <&opi_backlight>;
        {lcd_power_ref}
        {lcd_vio}
        {write_only}
        width-mm = <{round(lcd["width_mm"])}>;
        height-mm = <{round(lcd["height_mm"])}>;
        format = "r5g6b5";
        panel-timing {{
            clock-frequency = <0>;
            hactive = <320>;
            vactive = <480>;
            hback-porch = <0>;
            hfront-porch = <0>;
            hsync-len = <0>;
            vback-porch = <0>;
            vfront-porch = <0>;
            vsync-len = <0>;
        }};
    }};
}};

&i2c{mode} {{
    #address-cells = <1>;
    #size-cells = <0>;
    status = "okay";
    pinctrl-names = "default";
    pinctrl-0 = <&{pinmux}>;
    clock-frequency = <{touch["i2c_frequency"]}>;

    touchscreen@{touch["i2c_address"]:x} {{
        compatible = "goodix,gt911";
        reg = <0x{touch["i2c_address"]:x}>;
        interrupt-parent = <&gpio{irq_bank}>;
        interrupts = <{irq_line} {IRQ[touch["interrupt_trigger"]]}>;
        irq-gpios = {signal(tpin["interrupt"], 0)};
        reset-gpios = {signal(tpin["reset"], 0)};
        {touch_vio}
        {" ".join(axes)}
    }};
}};
'''
    output.mkdir(parents=True, exist_ok=True)
    (output / "opi-terminal.dtso").write_text(overlay, encoding="utf-8")
    filename = COMPATIBLE + ".bin"
    payload = firmware(lcd["init_sequence_file"])
    (output / filename).write_bytes(payload)
    (output / (filename + ".sha256")).write_text(f"{hashlib.sha256(payload).hexdigest()}  {filename}\n")
    (output / "display.env").write_text(f"OPI_QT_BACKEND={config['gui']['backend']}\nOPI_REQUIRE_TOUCH=yes\n")
    (output / "resolved-hardware.json").write_text(json.dumps({
        "chip_select": chip_select, "i2c_controller": mode, "i2c_address": touch["i2c_address"],
        "init_source": lcd["init_sequence_file"], "init_status": "requires on-board verification",
        "lcd_board_pins": pins, "touch_board_pins": tpin,
        "backlight_control": lcd["backlight_control"],
        "spi_frequency": lcd["spi_frequency"], "i2c_frequency": touch["i2c_frequency"],
        "lcd_power": lcd["power"], "touch_power": touch["power"],
        "lcd_io_voltage": lcd["io_voltage"], "touch_io_voltage": touch["io_voltage"],
        "lcd_size_mm": [lcd["width_mm"], lcd["height_mm"]],
    }, indent=2) + "\n")


def selftest(config, output):
    mirrored = copy.deepcopy(config)
    mirrored["pin_numbering"] = "adapter_mirrored_pairs"
    mirrored["lcd"]["pins"]["sclk"] = 24
    mirrored["lcd"]["pins"]["dc"] = 17
    assert normalize_pins(mirrored)["lcd"]["pins"]["sclk"] == 23
    assert normalize_pins(mirrored)["lcd"]["pins"]["dc"] == 18
    fixture = copy.deepcopy(config)
    fixture["pin_numbering"] = "board"
    fixture["lcd"].update(
        wiring_confirmed=True, interface="4-wire", width_mm=49, height_mm=74,
        power="header", supply_voltage=3.3, io_voltage=3.3, pwm_frequency=1000, backlight_control="gpio-pwm",
        pins=dict(sclk=23, mosi=19, miso=21, cs=24, dc=18, reset=22,
                  backlight=16, vcc=17, gnd=20),
    )
    fixture["touchscreen"].update(
        wiring_confirmed=True, power="header", supply_voltage=3.3, io_voltage=3.3,
        interrupt_trigger="falling",
        pins=dict(sda=27, scl=28, interrupt=37, reset=38, vcc=17, gnd=20),
    )
    assert not validate(fixture), validate(fixture)
    generate(fixture, output)
    invalid = copy.deepcopy(fixture)
    invalid["touchscreen"]["pins"].update(sda=19, scl=23)
    assert any("share physical pins" in message for message in validate(invalid))
    invalid = copy.deepcopy(fixture)
    invalid["lcd"]["pins"]["dc"] = 17
    assert any("LCD dc" in message for message in validate(invalid))
    invalid = copy.deepcopy(fixture)
    invalid["wifi"]["hotspot"]["password"] = "fixture only"
    assert any("Remove the hotspot password" in message for message in validate(invalid))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", type=Path, default=ROOT / "config/hardware.yaml")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--defaults", type=Path)
    parser.add_argument("--allow-incomplete", action="store_true")
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args()
    config = yaml.safe_load(args.config.read_text(encoding="utf-8"))
    try:
        config = normalize_pins(config)
        errors = validate(config)
    except (KeyError, TypeError, ValueError) as error:
        parser.error(f"Malformed hardware configuration: {error}")
    # Secrets are an error in every profile, including validation-only jobs.
    if any("Remove the hotspot password" in message for message in errors):
        parser.error("Do not use a password in the versioned hardware file")
    lines = [f"- {message}" for message in errors] or ["- All required hardware parameters passed validation."]
    report = "# Hardware configuration\n\n" + "\n".join(lines) + "\n"
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(report, encoding="utf-8")
    print(report, end="")
    if args.defaults:
        if any(message.startswith("Hotspot") for message in errors):
            parser.error("Fix the hotspot defaults before building an image")
        values = config["wifi"]["hotspot"]
        keys = ("ssid", "autostart", "ipv4_address")
        args.defaults.write_text(json.dumps({key: values[key] for key in keys}, ensure_ascii=False) + "\n")
    if args.selftest:
        if args.output is None:
            parser.error("--selftest requires --output")
        selftest(config, args.output)
    elif not errors and args.output:
        generate(config, args.output)
    if errors and not args.allow_incomplete and not args.selftest:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
