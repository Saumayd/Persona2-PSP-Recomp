"""Read-only PS1/PSP scene comparison. Reports offsets and candidate IDs, never dialogue."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

import restoration


def unpack(data, size):
    if not 0 <= size <= 16 * 1024 * 1024:
        raise ValueError("Invalid chunk size")
    out = bytearray()
    i = 0
    while i < len(data) and len(out) < size:
        op = data[i]
        i += 1
        if op < 128:
            end = i + op + 1
            if end > len(data):
                raise ValueError("Short literal")
            out.extend(data[i:end])
            i = end
        else:
            if i == len(data) or data[i] >= len(out):
                raise ValueError("Invalid back-reference")
            distance = data[i] + 1
            i += 1
            count = (op & 127) + 3
            # Overlapping references repeat their own output.
            out.extend((out[-distance:] * (1 + count // distance))[:count])
    if len(out) != size:
        raise ValueError("Decoded size mismatch")
    return bytes(out)


def sectors(image, lba, size):
    count = (size + 2047) // 2048
    if size > 64 * 1024 * 1024:
        raise ValueError("Unexpected file size")
    image.seek(lba * 2352)
    raw = image.read(count * 2352)
    if len(raw) != count * 2352:
        raise ValueError("Truncated disc")
    return b"".join(raw[i+24:i+2072] for i in range(0, len(raw), 2352))[:size]


def psx_files(image):
    pvd = sectors(image, 16, 2048)
    if pvd[:6] != b"\x01CD001":
        raise ValueError("Expected single-track MODE2/2352 BIN")
    root = sectors(image, struct.unpack_from("<I", pvd, 158)[0],
                   struct.unpack_from("<I", pvd, 166)[0])
    entries = {}
    i = 0
    while i < len(root):
        if not root[i]:
            i = (i // 2048 + 1) * 2048
            continue
        name = root[i+33:i+33+root[i+32]].split(b";")[0]
        entries[name] = (struct.unpack_from("<I", root, i+2)[0],
                         struct.unpack_from("<I", root, i+10)[0])
        i += root[i]
    boot = sectors(image, *entries[b"SYSTEM.CNF"])
    serial = re.search(rb"SLPS_\d{3}\.\d{2}", boot)
    if not serial:
        raise ValueError("Unknown Japanese disc")
    return serial.group().decode(), list(struct.iter_unpack("<II", sectors(image, *entries[b"FILEPOS.DAT"])))


def sections(raw):
    if raw[:4] != b"\x0a\0\0\0":
        return []
    result = []
    start = 48
    for length in struct.unpack_from("<10I", raw, 4):
        end = start + length
        if end > len(raw):
            raise ValueError("Bad event section")
        result.append((start, raw[start:end]))
        start = (end + 15) & ~15
    return result


def labels(script):
    if len(script) < 24:
        return ()
    _, start, count, end, _, text = struct.unpack_from("<6I", script)
    if start != 24 or start + count * 72 != end or not end <= text <= len(script):
        return ()
    return tuple(script[i:i+64].split(b"\0")[0] for i in range(start, end, 72))


def chunks(data, tag):
    for match in re.finditer(re.escape(struct.pack("<I", tag)), data):
        pos = match.start()
        if pos % 4 or pos + 12 > len(data):
            continue
        length, size = struct.unpack_from("<II", data, pos + 4)
        if 12 < length <= len(data) - pos:
            yield pos, size, data[pos+12:pos+length]


def compare(psx, iso):
    info = restoration.scan(iso)
    with psx.open("rb") as disc:
        serial, files = psx_files(disc)
        game = {"SLPS_021.00": "ULUS10584", "SLPS_027.85": "ULJM06081"}.get(serial)
        if not game or game != info["disc"]:
            raise ValueError("Expected Japanese IS with US PSP IS, or Deluxe EP with Japanese PSP EP")
        is_sin = game == "ULUS10584"
        maps = {}
        for index, (lba, size) in enumerate(files):
            if size < 2048 or size > 2**21:
                continue
            data = sectors(disc, lba, size)
            for pos, length, payload in chunks(data, 0x10201 if is_sin else 0x201):
                if not re.match(rb".\d{4}\.smd", payload, re.S):
                    continue
                scene = unpack(payload, length)
                for offset, n, packed in chunks(data, 0x80201 if is_sin else 0x201):
                    if offset <= pos or not packed.startswith(b"\x03\x18\0\0\0\x81\x03"):
                        continue
                    script = unpack(packed, n)
                    maps.setdefault(hashlib.sha256(scene).digest(), []).append(
                        (index, labels(script), script))
                    break
    report = []
    with iso.open("rb") as image:
        for event in info["events"]:
            raw = restoration.event_bytes(image, event)
            parts = sections(raw)
            if not parts:
                continue
            scene = parts[1][1]
            base, script = parts[8]
            names = labels(script)
            if not names:
                continue
            candidates = []
            for trim in range(4):
                key = hashlib.sha256(scene[:len(scene)-trim]).digest()
                for index, other, original in maps.get(key, []):
                    candidates.append(dict(file=index, labels_equal=names == other,
                                           identical_script=script == original))
            text = struct.unpack_from("<I", script, 20)[0]
            hits = [base + m.start() for m in re.compile("Fuhrer".encode("utf-16le")).finditer(script, text)
                    if m.start() % 2 == 0] if is_sin else []
            report.append(dict(slot=event["slot"], map=scene[:8].decode("ascii", "replace"),
                               candidates=candidates, name_offsets=hits))
    return dict(psx=serial, psp=game, slots=len(info["events"]), scenes=report)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bin", type=Path)
    parser.add_argument("iso", type=Path)
    args = parser.parse_args()
    print(json.dumps(compare(args.bin, args.iso), indent=2))
