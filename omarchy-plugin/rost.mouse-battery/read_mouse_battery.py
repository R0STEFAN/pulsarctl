#!/usr/bin/env python3
"""Read battery percentage, charging status, and voltage from Compx 379a wireless mice.

Protocol (verified on Hator Pulsar 3 Wireless, USB ID 379a:3907):
- HID interface with Usage Page 0xFF02 and Report ID 0x08 (17-byte reports).
- Request:  [0x08, 0x04, 0x00 * 14, checksum]
- Response: [0x08, 0x04, ..., len, level, charging, volt_hi, volt_lo, ..., checksum]
  checksum = (0x55 - sum(bytes[0:16])) & 0xFF
"""

from __future__ import annotations

import glob
import json
import os
import select
import sys
import time

VENDOR_ID = "379a"
RECEIVER_PIDS = {"3907"}
TIMEOUT_SEC = 0.8
MAX_ATTEMPTS = 2


def has_ff02_report_08(hidraw_name: str) -> bool:
    desc_path = f"/sys/class/hidraw/{hidraw_name}/device/report_descriptor"
    try:
        with open(desc_path, "rb") as f:
            desc = f.read(512)
    except OSError:
        return False
    return b"\x06\x02\xff" in desc and b"\x85\x08" in desc


def find_devices() -> list[tuple[str, str, str]]:
    """Return matching (dev_path, vid, pid) tuples, prioritizing non-receiver (wired) PIDs."""
    wired: list[tuple[str, str, str]] = []
    receivers: list[tuple[str, str, str]] = []
    for sys_dir in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        name = os.path.basename(sys_dir)
        uevent_path = os.path.join(sys_dir, "device", "uevent")
        try:
            with open(uevent_path, "r", encoding="utf-8", errors="ignore") as f:
                uevent = f.read(2048)
        except OSError:
            continue

        hid_id = ""
        for line in uevent.splitlines():
            if line.startswith("HID_ID="):
                hid_id = line.split("=", 1)[1].strip()
                break
        parts = hid_id.split(":")
        if len(parts) != 3:
            continue
        vid = parts[1][-4:].lower()
        pid = parts[2][-4:].lower()
        if vid != VENDOR_ID:
            continue
        if not has_ff02_report_08(name):
            continue

        entry = (f"/dev/{name}", vid, pid)
        if pid in RECEIVER_PIDS:
            receivers.append(entry)
        else:
            wired.append(entry)
    return wired + receivers


def build_battery_query() -> bytes:
    pkt = bytearray(17)
    pkt[0] = 0x08
    pkt[1] = 0x04
    pkt[16] = (0x55 - sum(pkt[:16])) & 0xFF
    return bytes(pkt)


def query_device(dev_path: str) -> dict:
    pkt = build_battery_query()
    fd = os.open(dev_path, os.O_RDWR | os.O_NONBLOCK)
    try:
        # Drain stale reports so we read the fresh reply.
        for _ in range(16):
            r, _, _ = select.select([fd], [], [], 0.015)
            if not r:
                break
            try:
                if not os.read(fd, 64):
                    break
            except BlockingIOError:
                break

        for attempt in range(MAX_ATTEMPTS):
            if attempt > 0:
                time.sleep(0.15)
            os.write(fd, pkt)

            for _ in range(8):
                r, _, _ = select.select([fd], [], [], TIMEOUT_SEC)
                if not r:
                    break
                try:
                    data = os.read(fd, 64)
                except BlockingIOError:
                    continue
                if not data or len(data) < 17:
                    continue
                if data[0] != 0x08 or data[1] != 0x04:
                    continue
                expected = (0x55 - sum(data[:16])) & 0xFF
                if data[16] != expected:
                    continue

                level = int(data[6])
                charging_raw = int(data[7])
                voltage_mv = int.from_bytes(data[8:10], "big")
                valid_voltage = voltage_mv if 2500 <= voltage_mv <= 5000 else None

                if not (0 <= level <= 100):
                    continue

                # Some Compx receivers reply with zeroes when the mouse is asleep/off.
                connected = not (level == 0 and valid_voltage is None and charging_raw == 0)
                return {
                    "ok": True,
                    "connected": connected,
                    "level": level,
                    "charging": charging_raw != 0,
                    "chargingRaw": charging_raw,
                    "voltageMv": valid_voltage,
                }

        return {"ok": False, "connected": False, "error": "no_response"}
    finally:
        os.close(fd)


def main() -> int:
    devices = find_devices()
    if not devices:
        print(json.dumps({"ok": False, "connected": False, "error": "device_not_found"}))
        return 0

    last_error = "no_response"
    permission_denied = False
    for dev_path, vid, pid in devices:
        try:
            res = query_device(dev_path)
        except PermissionError:
            permission_denied = True
            last_error = "permission_denied"
            continue
        except OSError as exc:
            last_error = type(exc).__name__
            continue

        if res.get("ok"):
            res["vid"] = vid
            res["pid"] = pid
            res["wired"] = pid not in RECEIVER_PIDS
            print(json.dumps(res))
            return 0
        last_error = str(res.get("error", "no_response"))

    if permission_denied:
        last_error = "permission_denied"
    print(json.dumps({"ok": False, "connected": False, "error": last_error}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
