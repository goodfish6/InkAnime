"""Bundle the two sample JPEGs and build a self-contained Velxio project."""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "InkAnime"
BOARD = "xiao-esp32s3-sense"
GROUP = "group-" + BOARD
PINS = [
    ("D8", "SCK", "#eaa348", 88, 111.9072),
    ("D10", "MOSI", "#51acdf", 63, 102.306),
    ("D0", "CS", "#c080ec", 25, 73.5024),
    ("D1", "D/C", "#54bf90", 37, 92.7048),
    ("D2", "RST", "#fa7088", 50, 83.1036),
    ("3V3", "LED", "#e87561", 50, 121.5084),
    ("3V3", "VCC", "#e44d4d", 50, 54.3),
    ("GND", "GND", "#929dad", 37, 63.9012),
]


def wire(index, pin, signal, color, dy, dx):
    left = pin in ("D0", "D1", "D2")
    x1 = 65 + (7 if left else 83)
    y1 = 120 + dy
    x2 = 235 + dx
    y2 = 45 + 293.2
    x = x1 - (index + 1) * 7 if left else x1 + (index + 1) * 7
    y = 355 + index * 7
    return {
        "id": f"wire-{index}", "color": color,
        "start": {"componentId": BOARD, "pinName": pin, "x": x1, "y": y1},
        "end": {"componentId": "tft", "pinName": signal, "x": x2, "y": y2},
        "waypoints": [{"x": x, "y": y1}, {"x": x, "y": y}, {"x": x2, "y": y}],
    }


def main():
    header = ["#pragma once", "#include <stdint.h>", "namespace Samples {"]
    for name in ["turtle", "park"]:
        jpeg = (ROOT / "samples" / f"{name}.jpg").read_bytes()
        header.append(f"constexpr uint8_t {name}[] = {{")
        for start in range(0, len(jpeg), 24):
            header.append("    " + ", ".join(map(str, jpeg[start:start+24])) + ",")
        header.append("};")
    header.append("}")
    (SOURCE / "samples.h").write_text("\n".join(header) + "\n", encoding="utf8")
    files = ["InkAnime.ino", "firmware.cpp", "renderer.h", "screen.h", "camera_setup.h",
             "model_data.h", "samples.h"]
    project = {
        "format": "velxio-project", "version": 1, "name": "InkAnime",
        "boards": [{"id": BOARD, "boardKind": BOARD, "x": 65, "y": 120,
                    "activeFileGroupId": GROUP, "languageMode": "arduino", "serialBaudRate": 0}],
        "fileGroups": {GROUP: [
            {"name": name, "content": (SOURCE / name).read_text(encoding="utf8")}
            for name in files
        ]},
        "components": [{"id": "tft", "metadataId": "ili9341", "x": 235, "y": 45, "properties": {}}],
        "wires": [wire(i, *pin) for i, pin in enumerate(PINS)],
        "activeBoardId": BOARD,
    }
    (ROOT / "InkAnime.vlx").write_text(json.dumps(project, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
