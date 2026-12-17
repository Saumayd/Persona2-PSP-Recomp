"""Index local PSP discs, prepare lossless music overrides and compare story archives."""
import argparse
import gzip
import hashlib
import json
import os
from pathlib import Path
import struct
import shutil
import subprocess
import tempfile
import zlib

import prepare_p2_iso as prep


def music_key(data):
    key = 14695981039346656037
    for byte in data[:512]:
        key = ((key ^ byte) * 1099511628211) & 0xffffffffffffffff
    return str(key)


def music(image, base, size):
    image.seek(base)
    length = int.from_bytes(image.read(4), "little")
    if not 4 <= length <= min(65536, size) or length % 4:
        raise ValueError("Invalid BGMALL table")
    image.seek(base)
    offsets = struct.unpack(f"<{length // 4}I", image.read(length))
    for slot, off in enumerate(offsets):
        if not off or off + 512 > size:
            continue
        image.seek(base + off)
        data = image.read(512)
        if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
            continue
        rate = struct.unpack_from("<I", data, 24)[0]
        fact = data.find(b"fact")
        if fact < 0 or fact > 500 or rate != 44100:
            continue
        samples = struct.unpack_from("<I", data, fact + 8)[0]
        smpl = data.find(b"smpl")
        loop = None
        if 0 <= smpl <= 452 and struct.unpack_from("<I", data, smpl + 36)[0]:
            skip = struct.unpack_from("<I", data, fact + 12)[0] or 368
            loop = [max(0, x - skip) for x in struct.unpack_from("<II", data, smpl + 52)]
        yield dict(slot=slot, key=music_key(data), samples=samples, loop=loop,
                   seconds=round(samples / rate, 3))


def archive(image, base, size):
    # Both observed P2PT_ALL tables have a constant directory and 28-byte rows.
    image.seek(base + 2048)
    packet = image.read(16)
    length = int.from_bytes(packet[8:12], "little")
    if packet[:4] != b"TOC " or not 80 <= length <= min(size - 2064, 1048576):
        raise ValueError("Unsupported CPK table")
    table = image.read(length)
    magic, _, rows, strings, end, _, cols, stride, count = struct.unpack_from(">4sIIIIIHHI", table)
    if (magic != b"@UTF" or cols != 8 or stride != 28 or rows + count * stride != strings
            or not 32 <= rows <= strings <= end <= len(table) - 8):
        raise ValueError("Unsupported CPK schema")
    for i in range(count):
        name, stored, decoded, offset, ident, _ = struct.unpack_from(">IIIQII", table, rows + 8 + i * stride)
        start = strings + 8 + name
        stop = table.find(b"\0", start, end + 8)
        if stop <= start or offset + 2048 + stored > size:
            raise ValueError("Invalid CPK entry")
        image.seek(base + 2048 + offset)
        digest = hashlib.sha256()
        remaining = stored
        while remaining:
            chunk = image.read(min(1048576, remaining))
            if not chunk:
                raise ValueError("Truncated CPK entry")
            digest.update(chunk)
            remaining -= len(chunk)
        yield dict(name=table[start:stop].decode("ascii"), id=ident, offset=base + 2048 + offset, bytes=stored,
                   unpacked=decoded, sha256=digest.hexdigest())


def event_slots(image, entry):
    if entry["bytes"] != entry["unpacked"] or entry["bytes"] < 4096:
        raise ValueError("Unsupported event archive layout")
    image.seek(entry["offset"])
    table = image.read(4096)
    for slot, (start, stop) in enumerate(struct.iter_unpack("<II", table)):
        if not 4096 <= start < stop <= entry["bytes"]:
            continue
        image.seek(entry["offset"] + start)
        if image.read(3) == b"\x1f\x8b\x08":
            yield dict(slot=slot, offset=entry["offset"] + start, capacity=stop - start)


def event_bytes(image, event):
    image.seek(event["offset"])
    decoder = zlib.decompressobj(31)
    raw = decoder.decompress(image.read(event["capacity"]), 16 * 1024 * 1024)
    if not decoder.eof or decoder.unused_data.strip(b"\0"):
        raise ValueError("Unexpected event length or trailing data")
    return raw


def revised_event(raw, edits, capacity):
    updated = bytearray(raw)
    last = 0
    if not edits:
        raise ValueError("No reviewed changes supplied")
    for edit in edits:
        offset = edit["offset"]
        before = bytes.fromhex(edit["before"])
        after = bytes.fromhex(edit["after"])
        if (not before or len(before) != len(after) or offset < last or
                raw[offset:offset + len(before)] != before):
            raise ValueError("Event bytes, length or edit order do not match")
        last = offset + len(before)
        updated[offset:last] = after
    packed = gzip.compress(bytes(updated), compresslevel=9, mtime=0)
    if len(packed) > capacity:
        raise ValueError("Edited event does not fit its original slot")
    return packed.ljust(capacity, b"\0")


def restore(iso, manifest, output):
    plan = json.loads(manifest.read_text(encoding="utf8"))
    info = scan(iso)
    if info["disc"] != plan["disc"] or prep.sha256_file(iso) != plan["iso_sha256"]:
        raise ValueError("Patch is for a different disc revision")
    event = next((e for e in info["events"] if e["slot"] == plan["slot"]), None)
    if not event:
        raise ValueError("Unknown event")
    with iso.open("rb") as src:
        raw = event_bytes(src, event)
        if hashlib.sha256(raw).hexdigest() != plan["event_sha256"]:
            raise ValueError("Event revision mismatch")
        packed = revised_event(raw, plan["edits"], event["capacity"])
        src.seek(0)
        with tempfile.TemporaryDirectory(dir=output.parent) as folder:
            copy = Path(folder) / "restored.iso"
            with copy.open("xb") as target:
                shutil.copyfileobj(src, target, 1024 * 1024)
                target.seek(event["offset"])
                target.write(packed)
            os.link(copy, output)


def scan(path):
    disc = prep.iso_disc_id(path)
    if not any(disc == item.replace("-", "") for group in prep.EXPECTED_DISC_IDS.values() for item in group):
        raise ValueError("Unsupported Persona 2 disc")
    with path.open("rb") as image:
        iso = prep.extract_iso
        files = {}
        iso.walk(image, iso.read_sectors(image, 16, iso.SECTOR)[156:190], "",
                 lambda n, l, s: files.update({n.lower(): (l * iso.SECTOR, s)}))
        prefix = "/psp_game/usrdir/"
        tracks = list(music(image, *files[prefix + "sdata/bgmall.bin"]))
        assets = list(archive(image, *files[prefix + "pack/p2pt_all.cpk"]))
        movies = {Path(k).name: v[1] for k, v in files.items() if k.startswith(prefix) and k.endswith(".pmf")}
        events = list(event_slots(image, next(a for a in assets if a["name"].lower() == "event.bin")))
        return dict(disc=disc, tracks=tracks, movies=movies, archive=assets, events=events)


def install(game, slot, source):
    info = scan(game / "disc.iso")
    track = next((t for t in info["tracks"] if t["slot"] == slot), None)
    if not track or not 0 < track["samples"] <= 44100 * 3600:
        raise ValueError("Unknown or invalid music slot")
    if sum(t["key"] == track["key"] for t in info["tracks"]) != 1:
        raise ValueError("Ambiguous track fingerprint")
    folder = game / "mods/hq-audio"
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / (track["key"] + ".s16le")
    if target.exists():
        raise ValueError("Move the previous override aside before installing another")
    with tempfile.TemporaryDirectory(dir=folder) as temporary:
        pcm = Path(temporary) / "audio.raw"
        subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", str(source.resolve(strict=True)),
                        "-map", "0:a:0", "-ac", "2", "-ar", "44100", "-f", "s16le",
                        "-fs", str(track["samples"] * 4 + 4096), str(pcm)], check=True, timeout=300)
        if pcm.stat().st_size != track["samples"] * 4:
            raise ValueError(f"Align input to exactly {track['samples']} stereo frames at 44100 Hz before installing")
        os.link(pcm, target)
    return target


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    index = sub.add_parser("index")
    index.add_argument("iso", type=Path)
    index.add_argument("output", type=Path)
    add = sub.add_parser("music")
    add.add_argument("game", type=Path)
    add.add_argument("slot", type=int)
    add.add_argument("audio", type=Path)
    patch = sub.add_parser("restore")
    patch.add_argument("iso", type=Path)
    patch.add_argument("manifest", type=Path)
    patch.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.action == "index":
        report = scan(args.iso)
        report["iso_sha256"] = prep.sha256_file(args.iso)
        with args.iso.open("rb") as image:
            for event in report["events"]:
                event["sha256"] = hashlib.sha256(event_bytes(image, event)).hexdigest()
        with args.output.open("x", encoding="utf-8") as out:
            json.dump(report, out, indent=2)
    elif args.action == "restore":
        restore(args.iso, args.manifest, args.output)
    else:
        print(install(args.game, args.slot, args.audio))
