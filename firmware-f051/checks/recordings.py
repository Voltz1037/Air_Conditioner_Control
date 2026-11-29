"""Convert published Broadlink frames to the same duration units as the learning ADC.
Pass a directory containing the unmodified SmartIR 2780.json and 1840.json.
Output is consumed by the host checks/roundtrip executable in captures mode.
"""
import base64
import json
import pathlib
import sys


def durations(command):
    packet = base64.b64decode(command, validate=True)
    assert packet[0] == 0x26
    size = int.from_bytes(packet[2:4], "little")
    stream = iter(packet[4:4 + size])
    ticks = [v or (next(stream) << 8) + next(stream) for v in stream]
    assert ticks[-1] > 1000
    return [round(v * 8192 / 269 / 4) for v in ticks[:-1]]


for profile, file_id in [(18, 2780), (19, 1840)]:
    codes = json.loads((pathlib.Path(sys.argv[1]) / f"{file_id}.json").read_text())["commands"]
    fans = ["auto", "level1", "level4", "level7"] if profile == 18 else ["auto", "low", "mid", "high"]
    for mode, name in enumerate(["heat_cool", "cool", "heat", "dry", "fan_only"]):
        if name not in codes:
            continue
        for fan, speed in enumerate(fans):
            for temp in range(16, 32):
                wave = durations(codes[name][speed][str(temp)])
                print(profile, 1, mode, fan, temp, len(wave), *wave)
    wave = durations(codes["off"])
    print(profile, 0, 1, 0, 26, len(wave), *wave)
