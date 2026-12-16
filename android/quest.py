"""Set up, check, or update one Plastic Platoon headset over Wi-Fi."""

import argparse
from ipaddress import IPv4Address
import json
from pathlib import Path
import re
import subprocess
import time


APK = Path(__file__).resolve().parents[1] / "build/android/PlasticPlatoonVR-debug.apk"
TARGET = Path.home() / ".android/plastic-platoon-quest.json"
ACTIVITY = "org.plasticplatoon.vr/.PlatoonActivity"


def adb(*args, timeout=10):
    result = subprocess.run(["adb", *args], capture_output=True, text=True, timeout=timeout)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or result.stdout.strip() or "ADB failed")
    return result.stdout.strip()


def identify(selector):
    model = adb(*selector, "shell", "getprop", "ro.product.model")
    serial = adb(*selector, "shell", "getprop", "ro.serialno")
    if "quest" not in model.lower() or serial.lower() in ("", "unknown", "null"):
        raise RuntimeError("Expected a Meta Quest with a readable device serial.")
    return model, serial


def setup():
    model, serial = identify(["-d"])
    routes = adb("-d", "shell", "ip", "-4", "route")
    match = re.search(r"\bdev wlan0\b.*?\bsrc ([\d.]+)", routes)
    if not match:
        raise RuntimeError("Connect the Quest to your trusted Wi-Fi network first.")
    address = str(IPv4Address(match[1]))
    print(f"Enabling Wi-Fi ADB on {model} at {address}:5555")
    adb("-s", serial, "tcpip", "5555")
    return {"serial": serial, "address": address}


def wireless(target):
    # Bind the install to the exact verified transport, even with USB plugged
    # in or if a DHCP lease changes between the check and the install.
    endpoint = f"{IPv4Address(target['address'])}:5555"
    for attempt in range(5):
        if attempt:
            time.sleep(1)
        for line in adb("devices", "-l").splitlines():
            fields = line.split()
            if len(fields) < 3 or fields[1] != "device":
                continue
            name = fields[0]
            paired = name.startswith(f"adb-{target['serial']}-") and "_adb-tls-connect" in name
            if name != endpoint and not paired:
                continue
            transport = re.search(r"\btransport_id:(\d+)", line)
            if not transport:
                raise RuntimeError("Update Android platform-tools for ADB transport IDs.")
            selector = ["-t", transport[1]]
            model, serial = identify(selector)
            if serial != target["serial"]:
                raise RuntimeError("Different headset at the saved address. Re-run setup over USB.")
            print(f"Verified {model} over Wi-Fi ({'paired ADB' if paired else endpoint}).")
            return selector
        if attempt in (0, 2):
            adb("connect", endpoint, timeout=6)
    raise RuntimeError("Wake the Quest and check Wi-Fi. After a reboot or IP change, "
                       "reconnect USB and run python3 android/quest.py setup.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("setup", "check", "install"),
                        help="setup enables unencrypted ADB on port 5555 via USB on a trusted LAN")
    parser.add_argument("--launch", action="store_true", help="open the game after install")
    args = parser.parse_args()
    if args.launch and args.action != "install":
        parser.error("--launch requires install")
    if args.action == "setup":
        target = setup()
        wireless(target)
        TARGET.parent.mkdir(mode=0o700, exist_ok=True)
        TARGET.touch(mode=0o600, exist_ok=True)
        TARGET.write_text(json.dumps(target) + "\n")
        print("Saved headset. Unplug USB and run python3 android/quest.py check.")
        return
    if not TARGET.exists():
        raise RuntimeError("Connect USB and run python3 android/quest.py setup first.")
    selector = wireless(json.loads(TARGET.read_text()))
    if args.action == "install":
        if not APK.is_file():
            raise RuntimeError(f"Build {APK.name} first. See android/README.md.")
        print(adb(*selector, "install", "-r", str(APK), timeout=300))
        if args.launch:
            print(adb(*selector, "shell", "am", "start", "-n", ACTIVITY))


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
        raise SystemExit(f"Quest: {error}")
