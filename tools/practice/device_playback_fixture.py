"""Build two ordinary audio-clock CXCs for the interactive device checks."""
import io
import json
import struct
import zipfile

from make_device_acceptance_chart import ROOT, click_audio, json_bytes, write_package


SECONDS = 30
DESCRIPTION = ("普通播放，30 秒，120 BPM。方块从左向右移动，每次落到最低点应听到一声。"
               "A 为青色、高音，B 为橙色、低音。")


def motion():
    # The horizontal position also makes a +/-5s seek visible. At 120 BPM each
    # one-beat bounce lands exactly on the next click, including after seeking.
    beats = SECONDS * 2
    yield dict(property="transform.position.x", startBeat=dict(numerator=0, denominator=1),
               durationBeats=dict(numerator=beats, denominator=1),
               startValue=-1.8, endValue=1.8, startSlope=1, endSlope=1)
    for half in range(beats * 2):
        y = 1 if half % 2 else -1
        yield dict(property="transform.position.y",
                   startBeat=dict(numerator=half if half % 2 else half // 2,
                                  denominator=2 if half % 2 else 1),
                   durationBeats=dict(numerator=1, denominator=2), startValue=y, endValue=-y,
                   startSlope=0 if half % 2 else 2, endSlope=2 if half % 2 else 0)


def make_package(variant):
    rgba, pitch = {"A": (b"\x14\xda\xff\xff", 1), "B": (b"\xff\x84\x16\xff", .5)}[variant]
    with zipfile.ZipFile(ROOT / "assets/projects/demo20s.cxc") as demo:
        entries = {name: demo.read(name) for name in demo.namelist() if name != "cuexis.cxc.json"}
    chart_path = "assets/charts/demo20s.cuexis.chart.json"
    chart = json.loads(entries[chart_path])
    chart["metadata"]["title"] = f"Device check {variant}"
    chart["audio"] = dict(version=1, mainMusic=dict(domain="asset", id="audio.main"))
    chart["behaviors"][0]["events"] = list(motion())
    chart["objects"][0]["components"]["cuexis.transform"]["scale"] = [.4, .4, .4]
    entries[chart_path] = json_bytes(chart)
    entries["assets/textures/test.texture.bin"] = struct.pack(
        "<8sIIQIIII", b"CXPRES01", 2, 1, 44, 1, 1, 2, 0) + rgba
    index_path = "assets/cuexis.asset-index.json"
    index = json.loads(entries[index_path])
    index["version"] = 2
    index["assets"].append(dict(id="audio.main", type="audio", source="audio/clicks.wav", dependencies=[]))
    entries[index_path] = json_bytes(index)
    entries["assets/audio/clicks.wav"] = click_audio(SECONDS, pitch)
    buffer = io.BytesIO()
    write_package(buffer, entries)
    return buffer.getvalue()
