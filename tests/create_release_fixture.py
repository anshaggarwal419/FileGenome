"""Create a deterministic, harmless FileGenome test folder."""
import struct
import tempfile
import zlib
from pathlib import Path


def png_chunk(tag, data):
    return (struct.pack(">I", len(data)) + tag + data +
            struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))


def grayscale_png(reverse=False, brightness=0):
    width, height = 72, 64
    gradient = bytes(32 + 2 * (width - 1 - x if reverse else x) + brightness
                     for x in range(width))
    pixels = b"".join(b"\0" + gradient for _ in range(height))
    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" +
            png_chunk(b"IHDR", header) +
            png_chunk(b"IDAT", zlib.compress(pixels)) +
            png_chunk(b"IEND", b""))


def create_fixture(folder):
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=False)
    original = grayscale_png()
    files = {
        "document.txt": b"A" * 1024,
        "document-copy.txt": b"A" * 1024,
        "equal-size-different.txt": b"B" * 1024,
        "photo.png": original,
        "photo-copy.png": original,
        "photo-brighter.png": grayscale_png(brightness=30),
        "photo-reversed.png": grayscale_png(reverse=True),
        "unique.bin": b"C" * 333
    }
    for name, data in files.items():
        (folder / name).write_bytes(data)
    return {
        "file_count": len(files),
        "total_bytes": sum(map(len, files.values())),
        "duplicate_groups": 2,
        "redundant_bytes": 1024 + len(original),
        "similar_pairs": 3
    }


if __name__ == "__main__":
    parent = Path(tempfile.mkdtemp(prefix="FileGenome-QA-", dir=Path.home()))
    target = parent / "sample"
    expected = create_fixture(target)
    print("Scan this folder:")
    print(target)
    print("\nExpected results:")
    for key, value in expected.items():
        print(f"{key}: {value}")
