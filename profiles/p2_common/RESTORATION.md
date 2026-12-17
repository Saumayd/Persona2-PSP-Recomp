# Restoration lab

Experimental tools for local assets. No restored dialogue, movies or music
are included. Build the game with this preview before testing the audio hook.
Use a separate copy for tests and keep the original ISO and saves.

Run from the extracted source directory with Python 3.10+.

    python profiles/p2_common/tools/restoration.py index "disc.iso" "inventory.json"

The index records the disc ID and SHA-256, BGM slots, lengths and loop points,
PSP movies and event slots. Numbers are per disc, not an OST track list.
It supports the CPK layouts tested on US Innocent Sin and Japanese Eternal
Punishment. Re-index each patched ISO. Keep reports local.

## Lossless music preview

With ffmpeg on PATH, use the game folder containing disc.iso. The example
uses a slot from the US hallway test. Verify the music and loop timing first.

    python profiles/p2_common/tools/restoration.py music "game" 160 "aligned.flac"

The input must decode to exactly the sample count in the index at 44.1 kHz.
This tool rejects a length mismatch to avoid drift. Align the intro and loop
before import. The tool writes stereo PCM under game/mods/hq-audio. Restart
the game to load it. Move that file outside the folder to revert. The game
still advances the original ATRAC stream. This does not replace FMV sound,
voices or sound effects. Lossless conversion cannot recover missing detail
from a compressed source.

## Event comparison

The event tool is for reviewed, equal-length edits in one decompressed
event at a time. It is not a text translator. Identify the correct scene,
character encoding and control codes before preparing a patch. A JSON plan
requires disc, iso_sha256, slot, event_sha256 and edits. Each edit contains
offset (byte offset in the uncompressed event), before and after (hex bytes).
Use ascending, non-overlapping offsets. The source and destination hashes
are not interchangeable. Use a new output filename on a filesystem with
hard link support and free space for a full disc copy.

    python profiles/p2_common/tools/restoration.py restore "disc.iso" "reviewed.json" "new-disc.iso"

The tool checks the input hashes and original bytes, recompresses the event
within its original capacity and writes a separate ISO. Verify archive
checksums, in-game text, line breaks, branches and saves before use. No real
dialogue edits have been verified. Do not distribute game images or scripts.
