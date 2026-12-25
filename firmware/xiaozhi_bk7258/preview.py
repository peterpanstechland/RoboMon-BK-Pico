"""Export only synthetic test_panel frames. Run verify.py before this script."""
import struct
from pathlib import Path

from PIL import Image

HOST = Path(__file__).resolve().parent / "out" / "host"
SIZE = 320
SCENES = (
    "ui-call-armed", "screen-06", "screen-07",
    "face-happy", "face-surprised", "face-cool",
    "face-angry", "face-sad", "face-loving",
)


def frame(name):
    raw = (HOST / (name + ".rgb565")).read_bytes()
    if len(raw) != SIZE * SIZE * 2:
        raise ValueError(f"Invalid frame length for {name}")
    image = Image.new("RGB", (SIZE, SIZE))
    image.putdata([
        ((pixel >> 11) * 255 // 31, ((pixel >> 5) & 63) * 255 // 63,
         (pixel & 31) * 255 // 31)
        for (pixel,) in struct.iter_unpack("<H", raw)
    ])
    return image


def main():
    output = HOST / "preview"
    output.mkdir(exist_ok=True)
    for name in ("home", "settings", "wifi", "list", "pair", "playing"):
        prefix = "xz-pc21" if name in ("pair", "playing") else "xz-pc2"
        frame("ui-" + name).save(output / f"{prefix}-{name}.png")
    frame("ui-bt-detail").save(output / "xz-pc21-detail.png")
    pitch = SIZE + 16
    deck = Image.new("RGB", (3 * pitch, pitch), (28, 28, 28))
    for i, name in enumerate(("ui-pair", "ui-paired", "ui-wake-listen")):
        deck.paste(frame(name), (8 + i * pitch, 8))
    deck.save(output / "xz-turn20-deck.png")
    grid = Image.new("RGB", (3 * pitch, 3 * pitch), (28, 28, 28))
    for i, name in enumerate(SCENES):
        grid.paste(frame(name), (8 + (i % 3) * pitch, 8 + (i // 3) * pitch))
    grid.save(output / "xz-turn19-faces.png")
    print(output)


if __name__ == "__main__":
    main()
