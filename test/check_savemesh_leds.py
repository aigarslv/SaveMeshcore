#!/usr/bin/env python3
"""Static check for the SaveMeshcore LED policy.

Firmware builds for every board are not possible in the unit test setup, so this
script reads the sources and fails if an LED can light while LEDs are off.
Files are discovered by searching the tree, so a new board is checked without
editing this script.

Checks:
  1. Every onBeforeTransmit() body that writes an LED gates the write on
     ledsEnabled() (in the same statement, or an earlier "if (!ledsEnabled())
     return;").
  2. RadioLibWrapper::startSendRaw() only calls the board hook. It must not
     read or restore the LED pin itself.
  3. In powerOff()/shutdownPeripherals() bodies that wait for a button, any LED
     write before the wait (the confirmation LED) is gated on ledsEnabled().
  4. UITask.cpp files that light LED_PIN before _board->powerOff() gate it on
     _board->ledsEnabled().
  5. examples/simple_repeater/main.cpp turns charging LED and LEDs off right
     after board.begin().

Run from the repository root: python3 test/check_savemesh_leds.py
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SEARCH_DIRS = ("src", "variants", "examples")
SOURCE_EXT = (".h", ".hpp", ".cpp", ".c", ".ino")

# Pins that can light an LED at the active level. LED_BLUE is not listed: the
# hooks that touch it only switch it off.
LED_WRITE = re.compile(
    r"(digitalWrite\s*\(\s*(P_LORA_TX_LED|LED_PIN|LED_BUILTIN|LED_RED|LED_GREEN|LED_STATUS|PIN_LED)\b"
    r"|neopixelWrite\s*\("
    r"|\bLed_[A-C]\.(setPixelColor|show)\b"
    r"|\bexpander\.digitalWrite\s*\(\s*EXP_PIN_LED)"
)

failures = []


def fail(path, msg):
    failures.append("%s: %s" % (os.path.relpath(path, ROOT), msg))


def source_files():
    for top in SEARCH_DIRS:
        for dirpath, _, names in os.walk(os.path.join(ROOT, top)):
            for name in names:
                if name.endswith(SOURCE_EXT):
                    yield os.path.join(dirpath, name)


def read(path):
    with open(path, "r", encoding="utf-8", errors="replace", newline="") as f:
        return f.read().replace("\r\n", "\n").replace("\r", "\n")


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def bodies(text, name):
    """Yield the body of every definition of function `name` found in text."""
    pat = re.compile(r"(?:\b\w+::)?\b" + re.escape(name) + r"\s*\([^)]*\)\s*(?:override\s*)?\{")
    for m in pat.finditer(text):
        i, depth = m.end(), 1
        while i < len(text) and depth:
            depth += (text[i] == "{") - (text[i] == "}")
            i += 1
        yield text[m.end():i - 1]


def ungated_led_writes(body):
    """Return LED write statements that are not gated on ledsEnabled()."""
    bad = []
    returned_early = False
    for stmt in body.split(";"):
        if re.search(r"if\s*\(\s*!\s*ledsEnabled\s*\(\s*\)\s*\)\s*return\b", stmt):
            returned_early = True
            continue
        if LED_WRITE.search(stmt) and not returned_early and "ledsEnabled" not in stmt:
            bad.append(" ".join(stmt.split()))
    return bad


def check_tx_hooks():
    hooks = 0
    for path in source_files():
        if path.endswith("RadioLibWrappers.cpp"):
            continue
        text = strip_comments(read(path))
        for name in ("onBeforeTransmit", "onAfterTransmit"):
            for body in bodies(text, name):
                hooks += 1
                if name == "onBeforeTransmit":
                    for stmt in ungated_led_writes(body):
                        fail(path, "onBeforeTransmit writes an LED without ledsEnabled(): %s" % stmt)

    if hooks == 0:
        fail(os.path.join(ROOT, "src"), "no onBeforeTransmit/onAfterTransmit definitions found")


def check_start_send_raw():
    path = os.path.join(ROOT, "src", "helpers", "radiolib", "RadioLibWrappers.cpp")
    text = strip_comments(read(path))
    if re.search(r"digitalRead|readTxLedLevel|P_LORA_TX_LED", text):
        fail(path, "must not read or write the TX LED pin; the board hook decides")
    found = False
    for body in bodies(text, "startSendRaw"):
        found = True
        if "onBeforeTransmit()" not in body:
            fail(path, "startSendRaw does not call onBeforeTransmit()")
    if not found:
        fail(path, "startSendRaw not found")


def check_power_off():
    for path in source_files():
        text = strip_comments(read(path))
        for name in ("powerOff", "shutdownPeripherals"):
            for body in bodies(text, name):
                m = re.search(r"\bwhile\s*\(", body)
                if not m:
                    # Some shutdown hooks drive active-low RGB pins without
                    # waiting for a button. LOW can light them at power-off.
                    variant = os.path.join(os.path.dirname(path), "variant.h")
                    if os.path.isfile(variant) and re.search(
                            r"(?m)^\s*#define\s+LED_STATE_ON\s+\(?(?:LOW|0)\b",
                            strip_comments(read(variant))):
                        for pin in re.findall(
                                r"digitalWrite\s*\(\s*(LED_(?:RED|GREEN|BLUE))\s*,\s*LOW\s*\)", body):
                            fail(path, "%s drives active-low %s LOW at shutdown" % (name, pin))
                    continue
                for stmt in ungated_led_writes(body[:m.start()]):
                    fail(path, "%s lights a confirmation LED without ledsEnabled(): %s" % (name, stmt))


def check_uitask():
    seen = 0
    for path in source_files():
        if os.path.basename(path) != "UITask.cpp":
            continue
        text = strip_comments(read(path))
        if "_board->powerOff()" not in text:
            continue
        for m in re.finditer(r"digitalWrite\s*\(\s*LED_PIN\s*,\s*LED_STATE_ON\s*\)", text):
            seen += 1
            before = text[max(0, m.start() - 200):m.start()]
            if "_board->ledsEnabled()" not in before:
                fail(path, "LED_PIN is lit before powerOff without _board->ledsEnabled()")
    if seen == 0:
        fail(os.path.join(ROOT, "src", "helpers", "ui"), "no UITask shutdown LED path found")


def check_main():
    path = os.path.join(ROOT, "examples", "simple_repeater", "main.cpp")
    text = strip_comments(read(path))
    m = re.search(r"board\.begin\(\)\s*;\s*board\.setChargingLedEnabled\(\s*false\s*\)\s*;\s*"
                  r"board\.setLedsEnabled\(\s*false\s*\)\s*;", text)
    if not m:
        fail(path, "board.begin() must be followed by setChargingLedEnabled(false) and setLedsEnabled(false)")


def main():
    check_tx_hooks()
    check_start_send_raw()
    check_power_off()
    check_uitask()
    check_main()
    if failures:
        print("LED policy check failed:")
        for f in failures:
            print("  " + f)
        return 1
    print("LED policy check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
