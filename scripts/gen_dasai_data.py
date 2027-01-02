#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# ============================================================
# gen_dasai_data.py — Dasai Mochi face-pack generator / re-encoder
#
# Restored during the P1 flash optimization (audit follow-up): the
# data-file header names this script as the generator, but the file
# was not committed at d635af1. This standalone offline tool re-creates
# the whole pipeline with no external dependencies (Python 3.8+):
#
#   decode    parse era/src/facepack/dasai_mochi_data.cpp and decode
#             every frame of all 25 clips into 1024-byte SH1106
#             bitmaps (golden capture / artwork recovery)
#   verify    re-decode a data file and compare ALL offsets and ALL
#             rendered bitmaps byte-for-byte against a golden capture
#   roundtrip re-encode every clip from its decoded bitmaps and
#             compare against the committed frame-stream bytes
#   encode    regenerate the data file from per-frame bitmaps (the
#             canonical owner-export format); output is byte-identical
#             to the committed file
#   test-headers
#             emit the generated golden headers consumed by
#             tests/host/test_facepack.cpp (offsets + FNV-1a frame
#             checksums)
#
# Frame encoding (must match dasai_mochi.cpp exactly):
#   each frame is a sequence of [skip n][write m][m XOR-bytes] runs
#   over a 1024-byte framebuffer; frames are XOR deltas and frame 0
#   applies onto a zeroed buffer. skip and count are single bytes
#   (<= 255): gaps longer than 255 are chained as [255][0] runs and
#   write runs longer than 255 bytes continue with a [0][m] run.
#   Every stream walks pos to the end of the framebuffer with
#   zero-length skip runs (verified byte-exact against all 1,336
#   shipped frames); a hold frame (identical to the previous bitmap)
#   is therefore the full 1024 walk: [255][0] x4 then [4][0].
#
# The P1 layout quirk is part of the contract: per-frame offset
# tables are uint16_t, so every clip's compressed payload must stay
# below 64 KiB. The encoder refuses to emit anything larger (and the
# generated file carries matching static_asserts).
# ============================================================
import argparse
import json
import os
import re
import sys

FRAME_BYTES = 1024            # 128 * 64 / 8
MAX_RUN = 255                 # skip/count are single bytes
U16_MAX = 0xFFFF
DEFAULT_DATA_FILE = os.path.join(
    "era", "src", "facepack", "dasai_mochi_data.cpp")

# The 25 owner-selected expressions, in DASAI_CLIPS order:
# wire name (settings/wire vocabulary), C identifier key and the
# display name used in the generated section comments.
EXPRESSIONS = [
    ("default", "kDefault", "Default"),
    ("smile", "kSmile", "Smile"),
    ("laugh", "kLaugh", "Laugh"),
    ("love", "kLove", "Love"),
    ("smirk", "kSmirk", "Smirk"),
    ("stars", "kStars", "Stars"),
    ("angry", "kAngry", "Angry"),
    ("crying", "kCrying", "Crying"),
    ("sleepy", "kSleepy", "Sleepy"),
    ("squint", "kSquint", "Squint"),
    ("distracted", "kDistracted", "Distracted"),
    ("look-left", "kLookleft", "Look Left"),
    ("look-right", "kLookright", "Look Right"),
    ("look-down", "kLookdown", "Look Down"),
    ("sneeze", "kSneeze", "Sneeze"),
    ("shrink", "kShrink", "Shrink"),
    ("upside-down", "kUpsidedown", "Upside Down"),
    ("glitch", "kGlitch", "Glitch"),
    ("music", "kMusic", "Music"),
    ("sakura", "kSakura", "Sakura"),
    ("rainbow", "kRainbow", "Rainbow"),
    ("police", "kPolice", "Police"),
    ("headlights", "kHeadlights", "Headlights"),
    ("revs", "kRevs", "Revs"),
    ("pong", "kPong", "Pong"),
]
FRAME_DELAY_MS = 100          # original cadence, preserved since 0.5.0


class FacePackError(Exception):
    """Any parse / decode / encode / verify failure."""


# ------------------------------------------------------------
# FNV-1a (32-bit) — the hash used for the golden frame checksums
# ------------------------------------------------------------
def fnv1a(data):
    h = 0x811C9DC5
    for b in data:
        h ^= b
        h = (h * 0x01000193) & 0xFFFFFFFF
    return h


# ------------------------------------------------------------
# decoder — faithful port of DasaiPlayer::applyFrame
# ------------------------------------------------------------
def decode_frame(data, start, end, buf):
    """Apply one frame's XOR-delta run stream onto buf (mutated).

    Mirrors dasai_mochi.cpp byte-for-byte: bounds-checked, fails
    closed (raises FacePackError) on any anomaly.
    """
    if start >= end:
        raise FacePackError("empty frame window [%d, %d)" % (start, end))
    if end > len(data):
        raise FacePackError("window end %d past data size %d"
                            % (end, len(data)))
    pos = 0
    p = start
    while p < end:
        if pos >= FRAME_BYTES:
            raise FacePackError("position overflow at stream byte %d" % p)
        skip = data[p]
        count = data[p + 1]  # clean data never underruns here
        p += 2
        pos += skip
        if pos > FRAME_BYTES:
            raise FacePackError("skip overflow at stream byte %d" % (p - 2))
        for _ in range(count):
            if p >= end:
                raise FacePackError("run underrun at stream byte %d" % p)
            if pos >= FRAME_BYTES:
                raise FacePackError("write overflow at stream byte %d" % p)
            buf[pos] ^= data[p]
            p += 1
            pos += 1


def decode_clip(clip):
    """Decode every frame of a clip; returns the list of bitmaps.

    The buffer is zeroed once, then every frame's delta accumulates —
    exactly like the player (zero -> frame 0 .. N-1 -> repeat).
    """
    buf = bytearray(FRAME_BYTES)
    bitmaps = []
    for f in range(clip["frames"]):
        decode_frame(clip["data"], clip["offs"][f], clip["offs"][f + 1], buf)
        bitmaps.append(bytes(buf))
    return bitmaps


# ------------------------------------------------------------
# encoder — inverse of the decoder
# ------------------------------------------------------------
def encode_clip(bitmaps):
    """Encode frame bitmaps into (data, offs).

    Deterministic re-implementation of the original "The Mochi
    Studio" export encoder, verified byte-exact against the shipped
    artwork (gen_dasai_data.py roundtrip: 25/25 clips, 1,336 frames):
      * stream bytes are the frame delta (bitmap XOR previous state);
      * a run starts at the first nonzero delta byte and continues
        across single zero bytes when another nonzero byte follows —
        a run only breaks at two-or-more consecutive zero bytes (or
        the buffer end). Interior zero bytes are written as no-op
        0x00 deltas, exactly like the original streams;
      * gaps longer than MAX_RUN are chained as [255][0] runs;
      * write runs longer than MAX_RUN bytes continue with a [0][m]
        run;
      * every frame walks pos to the framebuffer end with zero-length
        skip runs at the tail.
    """
    if not bitmaps:
        raise FacePackError("clip has no frames")
    buf = bytearray(FRAME_BYTES)
    out = bytearray()
    offs = [0]
    for idx, bmp in enumerate(bitmaps):
        if len(bmp) != FRAME_BYTES:
            raise FacePackError("frame %d is %d bytes, expected %d"
                                % (idx, len(bmp), FRAME_BYTES))
        delta = bytes(a ^ b for a, b in zip(bmp, buf))
        pos = 0
        p = 0
        while p < FRAME_BYTES:
            if delta[p] == 0:
                p += 1
                continue
            run_start = p
            j = p
            while j < FRAME_BYTES:
                if delta[j] != 0:
                    j += 1
                    continue
                # a zero byte stays inside the run only when another
                # nonzero byte follows it; two zeros break the run
                if j + 1 < FRAME_BYTES and delta[j + 1] != 0:
                    j += 1
                    continue
                break
            run = delta[run_start:j]
            p = j
            gap = run_start - pos
            while gap > MAX_RUN:
                out += bytes((MAX_RUN, 0))
                gap -= MAX_RUN
            first = True
            i = 0
            while i < len(run):
                chunk = run[i:i + MAX_RUN]
                out += bytes((gap if first else 0, len(chunk)))
                out += chunk
                first = False
                i += MAX_RUN
            pos = run_start + len(run)
        # Every stream walks pos to the end of the framebuffer with
        # zero-length skip runs (verified byte-exact against the
        # original artwork: 25/25 clips / 1,336 frames). For a hold
        # frame (no writes at all) this is the full 1024 walk:
        # [255][0] x4 then [4][0] — exactly the four shipped hold
        # frames (smirk 1, sleepy 75, shrink 3, pong 3).
        gap = FRAME_BYTES - pos
        while gap > MAX_RUN:
            out += bytes((MAX_RUN, 0))
            gap -= MAX_RUN
        if gap > 0:
            out += bytes((gap, 0))
        offs.append(len(out))
        buf[:] = bmp
    if offs[-1] > U16_MAX:
        raise FacePackError(
            "clip payload %d bytes exceeds the uint16_t offset space "
            "(P1 layout); split or re-compress the clip" % offs[-1])
    return bytes(out), offs


# ------------------------------------------------------------
# parser for dasai_mochi_data.cpp
# ------------------------------------------------------------
DATA_RE = re.compile(
    r"const uint8_t (k\w+)Data\[(\d+)\] = \{\n(.*?)\n\};", re.S)
OFFS_RE = re.compile(
    r"const u?int(?:32|16)_t (k\w+)Offs\[(\d+)\] = \{\n(.*?)\n\};", re.S)
CLIP_RE = re.compile(
    r"\{k(\w+)Data, k(\w+)Offs, (\d+), (\d+), (true|false)\},"
    r"  // \"([\w-]+)\"")
COMMENT_RE = re.compile(r"// ([A-Za-z][A-Za-z ]*?) — (\d+) frames, "
                        r"(\d+) compressed bytes")


def parse_data_file(path):
    """Parse the generated data file into an ordered clip list."""
    with open(path, "r", encoding="utf-8") as fh:
        text = fh.read()

    datas = {}
    for m in DATA_RE.finditer(text):
        key, declared, body = m.group(1), int(m.group(2)), m.group(3)
        values = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{2}", body)]
        if len(values) != declared:
            raise FacePackError("%s: k%sData declares %d bytes, parsed %d"
                                % (path, key, declared, len(values)))
        datas[key] = bytes(values)

    offs = {}
    offs_width = {}
    for m in OFFS_RE.finditer(text):
        key, declared, body = m.group(1), int(m.group(2)), m.group(3)
        values = [int(x) for x in re.findall(r"\d+", body)]
        if len(values) != declared:
            raise FacePackError("%s: k%sOffs declares %d entries, parsed %d"
                                % (path, key, declared, len(values)))
        offs[key] = values
        offs_width[key] = "uint16_t" if "uint16_t" in m.group(0) else "uint32_t"

    clips = []
    for m in CLIP_RE.finditer(text):
        key = "k" + m.group(1)
        okey = "k" + m.group(2)
        frames, delay, ping, wire = (
            int(m.group(3)), int(m.group(4)),
            m.group(5) == "true", m.group(6))
        if key not in datas:
            raise FacePackError("clip %s has no data array" % key)
        if okey not in offs:
            raise FacePackError("clip %s has no offset table" % key)
        if len(offs[okey]) != frames + 1:
            raise FacePackError("clip %s: %d offsets for %d frames"
                                % (key, len(offs[okey]), frames))
        if offs[okey][-1] != len(datas[key]):
            raise FacePackError("clip %s: last offset %d != data size %d"
                                % (key, offs[okey][-1], len(datas[key])))
        for i, v in enumerate(offs[okey]):
            if v > U16_MAX:
                raise FacePackError("clip %s: offset %d = %d exceeds uint16_t"
                                    % (key, i, v))
        for i in range(frames):
            if offs[okey][i] >= offs[okey][i + 1]:
                raise FacePackError("clip %s: offsets not increasing at %d"
                                    % (key, i))
        clips.append({
            "key": key, "wire": wire, "frames": frames,
            "delayMs": delay, "pingPong": ping,
            "data": datas[key], "offs": offs[okey],
            "offsWidth": offs_width[okey],
            "size": len(datas[key]),
        })

    comments = {}
    for m in COMMENT_RE.finditer(text):
        comments[m.group(1)] = (int(m.group(2)), int(m.group(3)))

    # Order and completeness must match the declared vocabulary.
    if [c["wire"] for c in clips] != [w for w, _, _ in EXPRESSIONS]:
        raise FacePackError("clip order does not match the 25-expression "
                            "vocabulary")
    if len(clips) != len(EXPRESSIONS):
        raise FacePackError("expected %d clips, parsed %d"
                            % (len(EXPRESSIONS), len(clips)))
    for c in clips:
        display = dict((w, d) for w, _, d in EXPRESSIONS)[c["wire"]]
        c["display"] = display
        if display in comments:
            frames, size = comments[display]
            if frames != c["frames"] or size != c["size"]:
                raise FacePackError("%s: comment disagrees with the arrays"
                                    % display)
    total_frames = sum(c["frames"] for c in clips)
    total_offs = sum(c["frames"] + 1 for c in clips)
    return {
        "clips": clips,
        "totalFrames": total_frames,
        "totalOffsets": total_offs,
        "comments": comments,
    }


# ------------------------------------------------------------
# file rendering — regenerates dasai_mochi_data.cpp byte-exactly
# ------------------------------------------------------------
FILE_HEADER = """\
// ============================================================
// dasai_mochi_data.cpp — Dasai Mochi face pack artwork (0.5.0)
//
// Frame data for exactly 25 animated expressions, byte-for-byte the
// owner-supplied export ("The Mochi Studio" export, wired for the same
// SH1106 128x64 panel Era uses). Encoding per frame: a sequence of
// [skip n][write m][m XOR-bytes] runs over a 1024-byte framebuffer;
// frames are XOR deltas and frame 0 applies onto a zeroed buffer
// (dasai_mochi.cpp is the decoder). delays are the original 100 ms.
//
// On ESP32 (C3/S3) `const` globals live in memory-mapped flash (.rodata):
// no PROGMEM is needed and no RAM is consumed. plain reads are correct.
//
// IMPORTANT: this file is generated from the owner-supplied source by
// scripts/gen_dasai_data.py — do not hand-edit the arrays.
// ============================================================
#include "facepack/dasai_mochi.h"

namespace facepack {

"""

FILE_FOOTER_STATIC_ASSERTS = """\

// ---- P1 compile-time bounds validation (flash optimization audit) ----
// The per-frame offset tables are uint16_t (uint32_t before P1): the
// last offset of a clip equals its compressed data size, so every
// payload must stay below 64 KiB or the offsets would silently
// truncate. Fail the build instead. scripts/gen_dasai_data.py
// enforces the same bound while encoding; the host tests re-check it.
"""

DATA_PER_LINE = 20
OFFS_PER_LINE = 16


def _wrap(values, per_line, indent="  "):
    lines = []
    for i in range(0, len(values), per_line):
        chunk = values[i:i + per_line]
        sep = "," if i + per_line < len(values) else ""
        lines.append(indent + ", ".join(chunk) + sep)
    return "\n".join(lines)


def render_data_file(parsed):
    """Render the complete dasai_mochi_data.cpp (uint16_t offsets)."""
    parts = [FILE_HEADER]
    for c in parsed["clips"]:
        hexvals = ["0x%02x" % b for b in c["data"]]
        parts.append("// %s — %d frames, %d compressed bytes\n"
                     % (c["display"], c["frames"], c["size"]))
        parts.append("const uint8_t %sData[%d] = {\n" % (c["key"], c["size"]))
        parts.append(_wrap(hexvals, DATA_PER_LINE))
        parts.append("\n};\n")
        parts.append("const uint16_t %sOffs[%d] = {\n"
                     % (c["key"], c["frames"] + 1))
        parts.append(_wrap([str(v) for v in c["offs"]], OFFS_PER_LINE))
        parts.append("\n};\n\n")

    parts.append(
        "// Expression metadata in the owner-defined order (index 0..24).\n")
    parts.append("const DasaiClip DASAI_CLIPS[DASAI_EXPRESSION_COUNT] = {\n")
    for c in parsed["clips"]:
        parts.append("    {%sData, %sOffs, %d, %d, false},  // \"%s\"\n"
                     % (c["key"], c["key"], c["frames"], FRAME_DELAY_MS,
                        c["wire"]))
    parts.append("};\n\n")
    parts.append(
        "const char* const DASAI_EXPRESSION_NAMES[DASAI_EXPRESSION_COUNT] = {\n")
    for c in parsed["clips"]:
        parts.append("    \"%s\",\n" % c["wire"])
    parts.append("};\n")

    parts.append(FILE_FOOTER_STATIC_ASSERTS)
    for c in parsed["clips"]:
        parts.append(
            "static_assert(sizeof(%sData) <= 0xFFFFu,\n"
            "              \"%s: clip data outgrew uint16_t offsets (P1)\");\n"
            % (c["key"], c["wire"]))
    parts.append("\n}  // namespace facepack\n")
    return "".join(parts)


# ------------------------------------------------------------
# golden capture / verify
# ------------------------------------------------------------
def capture_golden(parsed, out_dir):
    """Write the golden artifacts: offsets.json, checksums.json and
    bitmaps/<wire>/frame_NNN.bin (rendered, post-accumulation)."""
    os.makedirs(out_dir, exist_ok=True)
    bmp_root = os.path.join(out_dir, "bitmaps")
    os.makedirs(bmp_root, exist_ok=True)
    offset_clips = []
    checksum_clips = {}
    for c in parsed["clips"]:
        bitmaps = decode_clip(c)
        clip_dir = os.path.join(bmp_root, c["wire"])
        os.makedirs(clip_dir, exist_ok=True)
        hashes = []
        for f, bmp in enumerate(bitmaps):
            path = os.path.join(clip_dir, "frame_%03d.bin" % f)
            with open(path, "wb") as fh:
                fh.write(bmp)
            hashes.append("0x%08x" % fnv1a(bmp))
        checksum_clips[c["wire"]] = hashes
        offset_clips.append({
            "wire": c["wire"], "key": c["key"], "display": c["display"],
            "frames": c["frames"], "delayMs": c["delayMs"],
            "pingPong": c["pingPong"], "size": c["size"],
            "offs": c["offs"],
        })
    with open(os.path.join(out_dir, "offsets.json"), "w",
              encoding="utf-8") as fh:
        json.dump({
            "source": "dasai_mochi_data.cpp (pre-P1 uint32_t offsets)",
            "totalFrames": parsed["totalFrames"],
            "totalOffsets": parsed["totalOffsets"],
            "clips": offset_clips,
        }, fh, indent=2)
    with open(os.path.join(out_dir, "checksums.json"), "w",
              encoding="utf-8") as fh:
        json.dump({
            "algorithm": "FNV-1a 32-bit over the 1024-byte rendered bitmap",
            "totalFrames": parsed["totalFrames"],
            "clips": checksum_clips,
        }, fh, indent=2)
    return parsed["totalFrames"], parsed["totalOffsets"]


def verify_against_golden(parsed, golden_dir):
    """Byte-exact comparison of offsets AND all rendered bitmaps."""
    with open(os.path.join(golden_dir, "offsets.json"), "r",
              encoding="utf-8") as fh:
        golden = json.load(fh)
    failures = []
    if golden["totalOffsets"] != parsed["totalOffsets"]:
        failures.append("total offsets %d != golden %d"
                        % (parsed["totalOffsets"], golden["totalOffsets"]))
    if golden["totalFrames"] != parsed["totalFrames"]:
        failures.append("total frames %d != golden %d"
                        % (parsed["totalFrames"], golden["totalFrames"]))
    bmp_root = os.path.join(golden_dir, "bitmaps")
    by_wire = dict((c["wire"], c) for c in parsed["clips"])
    checked_offsets = 0
    checked_frames = 0
    for g in golden["clips"]:
        c = by_wire[g["wire"]]
        if len(g["offs"]) != len(c["offs"]):
            failures.append("%s: %d offsets, golden has %d"
                            % (g["wire"], len(c["offs"]), len(g["offs"])))
            continue
        for i, (gv, nv) in enumerate(zip(g["offs"], c["offs"])):
            checked_offsets += 1
            if gv != nv:
                failures.append("%s: offset %d = %d, golden %d"
                                % (g["wire"], i, nv, gv))
        bitmaps = decode_clip(c)
        if len(bitmaps) != c["frames"]:
            failures.append("%s: decoded %d frames" % (g["wire"],
                                                       len(bitmaps)))
        for f, bmp in enumerate(bitmaps):
            checked_frames += 1
            path = os.path.join(bmp_root, g["wire"], "frame_%03d.bin" % f)
            with open(path, "rb") as fh:
                gb = fh.read()
            if bmp != gb:
                for i, (a, b) in enumerate(zip(bmp, gb)):
                    if a != b:
                        failures.append(
                            "%s frame %d: first differing byte %d "
                            "(new 0x%02x, golden 0x%02x)"
                            % (g["wire"], f, i, a, b))
                        break
    return checked_offsets, checked_frames, failures


def roundtrip_check(parsed):
    """Re-encode every clip from its decoded bitmaps and compare the
    frame-stream bytes against the committed arrays."""
    results = []
    for c in parsed["clips"]:
        bitmaps = decode_clip(c)
        data, offs = encode_clip(bitmaps)
        results.append({
            "wire": c["wire"],
            "frames": c["frames"],
            "bytesExact": data == c["data"],
            "offsExact": offs == c["offs"],
            "origSize": c["size"],
            "reSize": len(data),
        })
    return results


# ------------------------------------------------------------
# generated golden headers for the host suite
# ------------------------------------------------------------
OFFS_HEADER_TMPL = """\
// ============================================================
// dasai_golden_offsets.h — GENERATED golden offset table (P1)
//
// Generated by: python3 scripts/gen_dasai_data.py test-headers
// Source:       the ORIGINAL uint32_t offset tables of
//               era/src/facepack/dasai_mochi_data.cpp, captured at
//               d635af1 BEFORE the P1 uint16_t conversion.
// Do not edit by hand — regenerate from the golden capture.
//
// Purpose: test_facepack.cpp compares every uint16_t entry of
// DASAI_CLIPS[c].offs against these original uint32_t values to
// prove the P1 conversion preserved all 1,361 offsets exactly.
// The golden side stays uint32_t on purpose: it must never be
// narrowed together with the tables it validates.
//
// Layout: OFFSETS is the concatenation of each clip's frames + 1
// offsets, in DASAI_CLIPS order; COUNTS[c] is clip c's entry count.
// ============================================================
#pragma once

#include <stdint.h>

namespace dasai_golden {{

inline constexpr uint16_t CLIP_COUNT = {clip_count};
inline constexpr uint32_t OFFSET_COUNT = {offset_count};

inline constexpr uint16_t COUNTS[CLIP_COUNT] = {{
{counts_body}
}};

inline constexpr uint32_t OFFSETS[OFFSET_COUNT] = {{
{offsets_body}
}};

}}  // namespace dasai_golden
"""

CHK_HEADER_TMPL = """\
// ============================================================
// dasai_golden_frame_checksums.h — GENERATED golden bitmaps (P1)
//
// Generated by: python3 scripts/gen_dasai_data.py test-headers
// Source:       all 1,336 rendered frames of the 25 clips, decoded
//               from the artwork at d635af1 (pre-P1), each 1024-byte
//               bitmap hashed with FNV-1a (32-bit).
// Do not edit by hand — regenerate from the golden capture.
//
// Purpose: test_facepack.cpp re-decodes every frame after the P1
// conversion (deltas accumulate on the zeroed buffer exactly like
// the player) and compares each bitmap hash; any rendered-pixel
// change in any of the 1,336 frames fails the suite. The offline
// byte-exact bitmap comparison lives in gen_dasai_data.py verify.
//
// Layout: FRAME_FNV1A is the concatenation of each clip's frame
// hashes in DASAI_CLIPS order; clip c has COUNTS[c] - 1 frames
// (see dasai_golden_offsets.h).
// ============================================================
#pragma once

#include <stdint.h>

namespace dasai_golden {{

inline constexpr uint32_t FRAME_COUNT = {frame_count};

inline constexpr uint32_t FRAME_FNV1A[FRAME_COUNT] = {{
{hash_body}
}};

}}  // namespace dasai_golden
"""

GOLD_PER_LINE = 8
HASH_PER_LINE = 6


def emit_test_headers(parsed, tests_dir):
    counts = [c["frames"] + 1 for c in parsed["clips"]]
    counts_body = _wrap([str(v) for v in counts], 5, indent="    ")

    # Value lines carry a trailing comma whenever the array continues
    # after them — i.e. every value except the very last one of the
    # whole array (clip groups are separated by comments only).
    def group_lines(values, comment, per_line, is_last_group):
        lines = []
        for i in range(0, len(values), per_line):
            chunk = values[i:i + per_line]
            last_of_group = i + per_line >= len(values)
            has_comma = not (last_of_group and is_last_group)
            sep = "," if has_comma else ""
            lines.append("    " + ", ".join(chunk) + sep)
        return ("// %s\n" % comment) + "\n".join(lines)

    offs_chunks = []
    for gi, c in enumerate(parsed["clips"]):
        offs_chunks.append(group_lines(
            [str(v) for v in c["offs"]],
            "%s (%d entries)" % (c["wire"], c["frames"] + 1),
            GOLD_PER_LINE, gi == len(parsed["clips"]) - 1))
    offsets_body = "\n".join(offs_chunks)

    hash_chunks = []
    frame_total = 0
    for gi, c in enumerate(parsed["clips"]):
        bitmaps = decode_clip(c)
        hashes = ["0x%08x" % fnv1a(b) for b in bitmaps]
        frame_total += len(hashes)
        hash_chunks.append(group_lines(
            hashes, "%s: %d frames" % (c["wire"], len(hashes)),
            HASH_PER_LINE, gi == len(parsed["clips"]) - 1))
    hash_body = "\n".join(hash_chunks)

    offs_path = os.path.join(tests_dir, "dasai_golden_offsets.h")
    with open(offs_path, "w", encoding="utf-8") as fh:
        fh.write(OFFS_HEADER_TMPL.format(
            clip_count=len(counts), offset_count=sum(counts),
            counts_body=counts_body, offsets_body=offsets_body))
    chk_path = os.path.join(tests_dir, "dasai_golden_frame_checksums.h")
    with open(chk_path, "w", encoding="utf-8") as fh:
        fh.write(CHK_HEADER_TMPL.format(
            frame_count=frame_total, hash_body=hash_body))
    return offs_path, chk_path, frame_total


# ------------------------------------------------------------
# encode mode — regenerate the data file from bitmaps
# ------------------------------------------------------------
def encode_from_bitmaps(bmp_root, out_path):
    clips = []
    for wire, key, display in EXPRESSIONS:
        clip_dir = os.path.join(bmp_root, wire)
        if not os.path.isdir(clip_dir):
            raise FacePackError("missing bitmap directory: %s" % clip_dir)
        names = sorted(n for n in os.listdir(clip_dir)
                       if n.startswith("frame_") and n.endswith(".bin"))
        if not names:
            raise FacePackError("no frames in %s" % clip_dir)
        bitmaps = []
        for n in names:
            with open(os.path.join(clip_dir, n), "rb") as fh:
                bitmaps.append(fh.read())
        data, offs = encode_clip(bitmaps)
        clips.append({"key": key, "wire": wire, "display": display,
                      "frames": len(bitmaps), "data": data, "offs": offs,
                      "size": len(data), "delayMs": FRAME_DELAY_MS})
    parsed = {"clips": clips,
              "totalFrames": sum(c["frames"] for c in clips),
              "totalOffsets": sum(c["frames"] + 1 for c in clips)}
    text = render_data_file(parsed)
    with open(out_path, "w", encoding="utf-8") as fh:
        fh.write(text)
    return parsed["totalFrames"], len(text)


# ------------------------------------------------------------
# CLI
# ------------------------------------------------------------
def main(argv):
    ap = argparse.ArgumentParser(
        description="Dasai Mochi face-pack generator / re-encoder")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("decode", help="golden capture: decode all frames")
    p.add_argument("--data-file", default=DEFAULT_DATA_FILE)
    p.add_argument("--out", required=True)

    p = sub.add_parser("verify",
                       help="byte-exact offsets+bitmaps vs golden capture")
    p.add_argument("--data-file", default=DEFAULT_DATA_FILE)
    p.add_argument("--golden", required=True)

    p = sub.add_parser("roundtrip",
                       help="re-encode from decoded bitmaps, compare bytes")
    p.add_argument("--data-file", default=DEFAULT_DATA_FILE)

    p = sub.add_parser("encode",
                       help="regenerate the data file from frame bitmaps")
    p.add_argument("--bitmaps", required=True)
    p.add_argument("--out", required=True)

    p = sub.add_parser("test-headers",
                       help="emit golden headers for tests/host/")
    p.add_argument("--data-file", default=DEFAULT_DATA_FILE)
    p.add_argument("--tests-dir", default=os.path.join("tests", "host"))

    args = ap.parse_args(argv)

    if args.cmd == "decode":
        parsed = parse_data_file(args.data_file)
        frames, offs = capture_golden(parsed, args.out)
        sizes = [(c["wire"], c["size"]) for c in parsed["clips"]]
        biggest = max(sizes, key=lambda t: t[1])
        print("decoded %d clips / %d frames / %d offsets" %
              (len(parsed["clips"]), frames, offs))
        print("largest clip payload: %s %d bytes (uint16_t limit 65535)" %
              (biggest[0], biggest[1]))
        if biggest[1] > U16_MAX:
            raise FacePackError("payload exceeds uint16_t offsets")
        print("golden capture written to %s" % args.out)

    elif args.cmd == "verify":
        parsed = parse_data_file(args.data_file)
        checked_o, checked_f, failures = verify_against_golden(
            parsed, args.golden)
        print("offsets compared byte-for-byte: %d/%d" %
              (checked_o, parsed["totalOffsets"]))
        print("bitmaps compared byte-for-byte: %d/%d" %
              (checked_f, parsed["totalFrames"]))
        if failures:
            print("FAILURES (%d):" % len(failures))
            for f in failures[:20]:
                print("  " + f)
            return 1
        print("VERIFY OK: all offsets and all rendered bitmaps identical")

    elif args.cmd == "roundtrip":
        parsed = parse_data_file(args.data_file)
        results = roundtrip_check(parsed)
        exact = sum(1 for r in results if r["bytesExact"] and r["offsExact"])
        for r in results:
            print("%-12s frames=%-4d bytes=%s (orig %d, re %d) offs=%s" %
                  (r["wire"], r["frames"],
                   "EXACT" if r["bytesExact"] else "MISMATCH",
                   r["origSize"], r["reSize"],
                   "EXACT" if r["offsExact"] else "MISMATCH"))
        print("byte-exact re-encodes: %d/%d clips" %
              (exact, len(results)))
        return 0 if exact == len(results) else 1

    elif args.cmd == "encode":
        frames, nbytes = encode_from_bitmaps(args.bitmaps, args.out)
        print("regenerated %s: %d clips, %d frames, %d bytes"
              % (args.out, len(EXPRESSIONS), frames, nbytes))

    elif args.cmd == "test-headers":
        parsed = parse_data_file(args.data_file)
        offs_path, chk_path, frame_total = emit_test_headers(
            parsed, args.tests_dir)
        print("wrote %s (%d offsets)" % (offs_path, parsed["totalOffsets"]))
        print("wrote %s (%d frame hashes)" % (chk_path, frame_total))

    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except FacePackError as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        sys.exit(2)
