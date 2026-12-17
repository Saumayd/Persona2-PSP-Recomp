"""Build a local Innocent Sin restoration from two supported original discs."""
import argparse
import gzip
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import tempfile
import zlib

import compare_scenes as scenes
import restoration

PSX_SHA1 = "87da7209fe29bd16bda1b7d76c023660f957ac73"
SCENE_HASH = "f21caaa9fcf9372f5720e76569a67f7e028c354a5b782e9e6343f2bd358af03a"
BUST_HASH = "45659353ddd64b43199527958de346b06490dfa862bac5e89f854a7ebf1fa1e0"
NAME = "Fuhrer".encode("utf-16le")
ORIGINAL = "Hitler".encode("utf-16le")
# PS1 font indices for the recurring four-glyph name, including speaker labels.
JP_NAME = struct.pack("<4H", 369, 170, 184, 149)
COUNTS = {44:1, 67:2, 85:7, 116:1, 138:8, 139:4, 143:2, 194:1, 204:4,
          205:1, 285:1, 286:1, 287:1, 296:1, 319:3, 321:2, 360:1}
SYMBOLS = (174, 175, 387, 395)
BATTLE = {
    "F_BE.BNP": (4, 2811904, "aa711dec483f0b0cb54a5bb55ef04f9742035a770244f3c4eac3d178297bdf0a"),
    "TM_EVE.BNP": (1075, 1376256, "8ba561df3b5df50b9d7850a033c3e05f33d4dfdb613d590858e40c80c1b93227"),
}


def expand_runs(payload):
    result = bytearray()
    pos = 0
    while pos < len(payload):
        op = payload[pos]
        pos += 1
        if op < 128:
            result.extend(payload[pos:pos+op+1])
            pos += op + 1
        else:
            result.extend(payload[pos:pos+1] * (3 + (op & 127)))
            pos += 1
    if pos != len(payload):
        raise ValueError("Truncated battle data")
    return bytes(result)


def battle_speaker(target, entry, offset, reference, digest):
    # Only change the speaker field. Soldiers also use the title in dialogue.
    if entry["sha256"] != digest or b"\x1d\x12\x0b\0" + JP_NAME not in reference:
        raise ValueError("Battle reference mismatch")
    start = entry["offset"] + offset
    target.seek(start)
    tag, length, size = struct.unpack("<III", target.read(12))
    if tag & 65535 != 0x101 or length < 12 or offset + length > entry["bytes"]:
        raise ValueError("Unexpected battle chunk")
    packed = target.read(length - 12)
    raw = expand_runs(packed)
    label = b'\x31\x14\0\0\0\0"\0'
    if len(raw) != size or raw.count(label + NAME) != 1:
        raise ValueError("Unexpected speaker labels")
    expected = raw.replace(label + NAME, label + ORIGINAL)
    revised = packed.replace(b'"\0' + NAME, b'"\0' + ORIGINAL)
    if expand_runs(revised) != expected:
        raise ValueError("Battle command stream changed")
    target.seek(start + 12)
    target.write(revised)
    target.seek(start + 12)
    if expand_runs(target.read(len(revised))) != expected:
        raise ValueError("Battle read-back mismatch")


def ps1_chunk(data, tag):
    _, size, packed = next(scenes.chunks(data, tag))
    return scenes.unpack(packed, size)


def dialogue(slot, script, original):
    text_start = struct.unpack_from("<I", script, 20)[0]
    jp_start = struct.unpack_from("<I", original, 20)[0]
    names = scenes.labels(original)
    if not names or not set(names).issubset(scenes.labels(script)):
        raise ValueError(f"Scene labels differ in {slot}")
    hits = [m.start() for m in re.compile(NAME).finditer(script, text_start) if not m.start() % 2]
    if slot == 139:
        # Title and 'Fuhrer Staat' are not speaker names in the PS1 script.
        hits = [i for i in hits if script[i-2:i] == b'"\0']
    if len(hits) != COUNTS[slot] or original[jp_start:].count(JP_NAME) != len(hits):
        raise ValueError(f"Name counts differ in {slot}")
    changed = bytearray(script)
    for i in reversed(hits):
        changed[i:i+len(NAME)] = ORIGINAL
        if script[i-8:i-2].lower() != b"t\0h\0e\0":
            continue
        # Drop the article within this one message. Keep the next message
        # address unchanged, including any jump targets into the text table.
        stop = changed.find(b"\x02\x11\x03\x11", i)
        if stop < 0 or stop % 2 or script[i-2:i] not in (b"\x20\x11", b"\x01\x11"):
            raise ValueError("Unrecognized message layout")
        start = i - 8
        if script[i-2:i] == b"\x01\x11":
            changed[start-2:start] = b"\x01\x11"
        changed[start:stop+4] = changed[i:stop+4] + bytes(8)
    return bytes(changed)


def portrait(gim, frame):
    if (len(frame) != 10240 or len(gim) != 38096 or gim[:4] != b"MIG."
            or struct.unpack_from("<4H", gim, 68) != (5, 0, 192, 192)):
        raise ValueError("Unexpected portrait layout")
    # PS1 slot 121 is indexed 96x96. PSP slot 120 uses a linear 192x192 GIM.
    result = bytearray(gim)
    for y in range(96):
        line = frame[512+y*96:512+(y+1)*96]
        doubled = bytes(v for pixel in line for v in (pixel, pixel))
        result[128+y*384:128+(y+1)*384] = doubled * 2
    for i, (color,) in enumerate(struct.iter_unpack("<H", frame[:512])):
        rgb = [((color >> shift) & 31) * 255 // 31 for shift in (0, 5, 10)]
        struct.pack_into("4B", result, len(result)-1024+i*4, *rgb, 255 if color else 0)
    return bytes(result)


def write_slot(target, offset, capacity, data):
    compressed = gzip.compress(data, compresslevel=9, mtime=0)
    # MSYS2 and stock Python can emit different block layouts. Smaller
    # deflate buffers can fit a tight slot without changing the payload.
    for memory in (7, 6, 5, 4, 9):
        if len(compressed) <= capacity:
            break
        codec = zlib.compressobj(9, zlib.DEFLATED, 31, memory)
        candidate = codec.compress(data) + codec.flush()
        if len(candidate) < len(compressed):
            compressed = candidate
    if len(compressed) > capacity:
        raise ValueError(f"Slot exceeds available space by {len(compressed)-capacity} bytes")
    target.seek(offset)
    target.write(compressed.ljust(capacity, b"\0"))
    target.seek(offset)
    if gzip.decompress(target.read(capacity)) != data:
        raise ValueError("Read-back mismatch")


def build(psx, iso, output):
    if output.exists():
        raise FileExistsError(output)
    with psx.open("rb") as disc, iso.open("rb") as source:
        digest = hashlib.sha1()
        for chunk in iter(lambda: disc.read(1048576), b""):
            digest.update(chunk)
        if digest.hexdigest() != PSX_SHA1:
            raise ValueError("Expected unmodified SLPS-02100 BIN")
        _, files = scenes.psx_files(disc)
        info = restoration.scan(iso)
        assets = {entry["name"]:entry for entry in info["archive"]}
        bust = assets["bstup.bin"]
        if info["disc"] != "ULUS10584" or bust["sha256"] != BUST_HASH:
            raise ValueError("Expected US ISO with original event and portrait archives")
        events = {entry["slot"]:entry for entry in info["events"]}
        # Theatre changes unrelated entries. Verify only the scenes we replace.
        slots = sorted(set(COUNTS).union(SYMBOLS))
        digest = hashlib.sha256()
        for slot in slots:
            if slot not in events:
                raise ValueError(f"Missing original event {slot}")
            digest.update(restoration.event_bytes(source, events[slot]))
        if digest.hexdigest() != SCENE_HASH:
            raise ValueError("The selected ISO has incompatible changes to story events.")
        with tempfile.TemporaryDirectory(dir=output.parent) as folder:
            candidate = Path(folder)/"disc.iso"
            with candidate.open("x+b") as target:
                source.seek(0)
                shutil.copyfileobj(source, target, 1048576)
                if target.tell() != iso.stat().st_size:
                    raise ValueError("Incomplete disc copy")
                for slot in slots:
                    entry = events[slot]
                    raw = bytearray(restoration.event_bytes(source, entry))
                    ps1 = scenes.sectors(disc, *files[181+slot])
                    parts = scenes.sections(bytes(raw))
                    if slot in COUNTS:
                        pos, script = parts[8]
                        revised = dialogue(slot, script, ps1_chunk(ps1, 0x80201))
                    else:
                        pos, tiles = parts[0]
                        revised = ps1_chunk(ps1, 0x201)
                        if len(revised) != len(tiles) or revised[:48] != tiles[:48]:
                            raise ValueError("Unexpected map layout")
                    raw[pos:pos+len(revised)] = revised
                    write_slot(target, entry["offset"], entry["capacity"], raw)
                source.seek(bust["offset"] + 120*8)
                start, end = struct.unpack("<II", source.read(8))
                source.seek(bust["offset"] + start)
                gim = gzip.decompress(source.read(end-start))
                frame = scenes.sectors(disc, files[168][0] + 121*5, 10240)
                write_slot(target, bust["offset"]+start, end-start, portrait(gim, frame))
                for name, (index, offset, digest) in BATTLE.items():
                    reference = scenes.sectors(disc, *files[index])
                    battle_speaker(target, assets[name], offset, reference, digest)
            os.link(candidate, output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("psx", "iso", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    build(args.psx, args.iso, args.output)
    print("Verified 17 dialogue events, two battle labels, four map events and one portrait.")
