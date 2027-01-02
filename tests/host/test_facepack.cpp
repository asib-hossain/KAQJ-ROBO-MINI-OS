// ============================================================
// test_facepack.cpp — Dasai Mochi face pack (0.5.0)
//
// Data + decoder + player + selection + config-schema coverage:
//   1. all 25 expressions decode cleanly (compression/boundaries)
//   2. offsets monotonic, frame counts match the clip table
//   3. XOR self-inverse (decode = exact re-decode of every frame)
//   4. frame 0 renders visible artwork from the zeroed buffer
//   5. player state machine: timing, loop restart, fail-closed paths
//   6. expression vocabulary mirrors the wire schema (era_config)
//   7. config parse: facePack optional/valid/invalid handling
//   8. settings round-trip (face pack fields)
//   9. P1 regression guard: every uint16_t offset equals its captured
//      pre-conversion uint32_t golden value (1,361 offsets) and all
//      1,336 rendered frames still hash identical to the golden
//      bitmaps (FNV-1a) — flash optimization audit
// 0.6.4 FIX 1: the FacesApp sections are RETIRED with the app — the
// on-device selector was removed together with the duplicate face
// menu rows. Resting-expression selection is now wire-only (website
// facePack.index + serial emotion words) and stays covered by the
// config-parse tests here and the era-web / mood suites.
// ============================================================
#include <string.h>

#include "net/era_config.h"
#include "facepack/dasai_mochi.h"
#include "os_core/settings_store.h"

#include "dasai_golden_offsets.h"
#include "dasai_golden_frame_checksums.h"

#include "test_main.h"

using net::ConfigStatus;
using net::EraRemoteConfig;
using net::parseEraConfig;
using net::ERA_FACE_PACK_COUNT;
using net::ERA_FACE_PACK_NAMES;
using net::eraFacePackIndex;

void run_facepack_tests() {
  using namespace facepack;

  // ---- 1. expression vocabulary ----
  CHECK(DASAI_EXPRESSION_COUNT == 25);
  const char* expectedOrder[25] = {
      "default",   "smile",  "laugh",   "love",    "smirk",
      "stars",     "angry",  "crying",  "sleepy",  "squint",
      "distracted", "look-left", "look-right", "look-down", "sneeze",
      "shrink",    "upside-down", "glitch", "music",  "sakura",
      "rainbow",   "police", "headlights", "revs",   "pong",
  };
  for (uint8_t i = 0; i < DASAI_EXPRESSION_COUNT; i++) {
    CHECK(DASAI_EXPRESSION_NAMES[i] != nullptr);
    CHECK(strcmp(DASAI_EXPRESSION_NAMES[i], expectedOrder[i]) == 0);
  }
  CHECK(dasaiExpressionIndex("default") == 0);
  CHECK(dasaiExpressionIndex("police") == 21);
  CHECK(dasaiExpressionIndex("headlights") == 22);
  CHECK(dasaiExpressionIndex("pong") == 24);
  CHECK(dasaiExpressionIndex("nope") == DASAI_EXPRESSION_COUNT);
  CHECK(dasaiExpressionIndex(nullptr) == DASAI_EXPRESSION_COUNT);
  // unknown expressions must NOT resolve to something playable
  CHECK(dasaiExpressionIndex("twerk") >= DASAI_EXPRESSION_COUNT);

  // ---- 2. clip table integrity + full decode of ALL 25 clips ----
  uint8_t bufA[DASAI_FRAME_BUFFER_BYTES];
  uint8_t bufB[DASAI_FRAME_BUFFER_BYTES];
  for (uint8_t c = 0; c < DASAI_EXPRESSION_COUNT; c++) {
    const DasaiClip& clip = DASAI_CLIPS[c];
    CHECK(clip.data != nullptr);
    CHECK(clip.offs != nullptr);
    CHECK(clip.frames >= 1);
    CHECK(clip.delayMs == 100);  // original cadence preserved
    CHECK(clip.pingPong == false);
    CHECK(clip.offs[0] == 0);
    CHECK(clip.offs[clip.frames] < 65536);  // P1: payload fits uint16_t
    for (uint16_t f = 0; f < clip.frames; f++) {
      CHECK(clip.offs[f] < clip.offs[f + 1]);  // monotonic offsets
      // (a) decode into bufA
      memset(bufA, 0, sizeof(bufA));
      CHECK(DasaiPlayer::applyFrame(clip, f, bufA));
      // (b) deterministic re-decode
      memset(bufB, 0, sizeof(bufB));
      CHECK(DasaiPlayer::applyFrame(clip, f, bufB));
      CHECK(memcmp(bufA, bufB, sizeof(bufA)) == 0);
      // (c) XOR self-inverse: applying the same frame AGAIN returns the
      //     buffer to the zero state (decode correctness proof)
      CHECK(DasaiPlayer::applyFrame(clip, f, bufB));
      bool allZero = true;
      for (size_t i = 0; i < sizeof(bufB); i++) allZero &= (bufB[i] == 0);
      CHECK(allZero);
    }
    // frame 0 must render visible artwork from the zeroed buffer
    memset(bufA, 0, sizeof(bufA));
    CHECK(DasaiPlayer::applyFrame(clip, 0, bufA));
    uint32_t lit = 0;
    for (size_t i = 0; i < sizeof(bufA); i++) lit += bufA[i];
    CHECK(lit > 1000);  // every expression has substantial frame-0 art
  }

  // ---- 3. decoder fail-closed paths (doctored clips) ----
  {
    // end beyond the clip's own data: a middle offset larger than the
    // final offset must abort via the dataSize bound (P1: offsets are
    // uint16_t, so the wild end is 0xFFFF — the absolute 64 KiB cap in
    // the decoder stays as belt-and-braces for a future type change)
    DasaiClip bad = DASAI_CLIPS[0];
    bad.frames = 3;
    uint16_t offs[4] = {0, 5, 0xFFFFu, 100};
    bad.offs = offs;
    memset(bufA, 0, sizeof(bufA));
    CHECK(!DasaiPlayer::applyFrame(bad, 1, bufA));
  }
  {
    DasaiClip bad = DASAI_CLIPS[0];
    bad.frames = 1;
    uint16_t offs[2] = {0, 4};  // run header claims more bytes than exist
    bad.offs = offs;
    // da_default_data[0..3] = ff 00 0b 02 -> skip 255, write 0, skip 11,
    // then byte 0x02 claims 2 more bytes but the window ends -> underrun
    memset(bufA, 0, sizeof(bufA));
    CHECK(!DasaiPlayer::applyFrame(bad, 0, bufA));
  }
  {
    // cumulative skip overflow: four 255-skips (pos 1020) then one
    // more 5-skip lands at 1025 — past the 1024-byte buffer
    DasaiClip bad = DASAI_CLIPS[0];
    bad.frames = 1;
    static uint8_t over[] = {0xff, 0x00, 0xff, 0x00, 0xff, 0x00,
                             0xff, 0x00, 0x05, 0x00};
    static uint16_t offs[2] = {0, (uint16_t)sizeof(over)};
    bad.data = over;
    bad.offs = offs;
    memset(bufA, 0, sizeof(bufA));
    CHECK(!DasaiPlayer::applyFrame(bad, 0, bufA));
  }
  {
    // write overflow: five 255-skips reach 1275 — even a zero-byte
    // write run then starts past the buffer edge
    DasaiClip bad = DASAI_CLIPS[0];
    bad.frames = 1;
    static uint8_t over2[12] = {0xff, 0x00, 0xff, 0x00, 0xff, 0x00,
                                0xff, 0x00, 0xff, 0x02, 0x00, 0x00};
    static uint16_t offs2[2] = {0, (uint16_t)sizeof(over2)};
    bad.data = over2;
    bad.offs = offs2;
    memset(bufA, 0, sizeof(bufA));
    CHECK(!DasaiPlayer::applyFrame(bad, 0, bufA));
  }

  // ---- 4. player state machine ----
  {
    DasaiPlayer p;
    CHECK(!p.running());
    p.start(DASAI_EXPRESSION_COUNT, 1000);  // invalid index
    CHECK(!p.running());
    p.start(0, 1000);  // default clip
    CHECK(p.running());
    CHECK(p.clipIndex() == 0);
    CHECK(p.frame() == 0);
    CHECK(p.nextFrameAt() == 1100);
    const DasaiPlayer& cp = p;  // const access to buffer
    uint8_t frame0[DASAI_FRAME_BUFFER_BYTES];
    memcpy(frame0, cp.buffer(), sizeof(frame0));

    p.tick(1099);  // window not elapsed
    CHECK(p.frame() == 0);
    p.tick(1100);  // advances to frame 1
    CHECK(p.frame() == 1);
    CHECK(p.nextFrameAt() == 1200);
    p.tick(1101);  // still inside frame 1's window
    CHECK(p.frame() == 1);

    // loop restart: default has 14 frames; after frame 13 the player
    // re-zeroes the buffer and replays frame 0 (same artwork).
    for (uint16_t f = 2; f <= 13; f++) p.tick(1000 + (uint32_t)f * 100);
    CHECK(p.frame() == 13);
    p.tick(1000 + 14 * 100);
    CHECK(p.running());
    CHECK(p.frame() == 0);
    CHECK(memcmp(cp.buffer(), frame0, sizeof(frame0)) == 0);
    p.stop();
    CHECK(!p.running());
  }

  // ---- 5. OS glue (configure/active/tick/draw) ----
  {
    configure(false, 0, 0);
    CHECK(!active());
    configure(true, 24, 0);  // pong
    CHECK(active());
    CHECK(expressionIndex() == 24);
    configure(true, 25, 0);  // invalid -> fail closed
    CHECK(!active());
    configure(true, 7, 0);   // crying
    CHECK(active());
    CHECK(expressionIndex() == 7);
    // switching restarts the animation (fresh frame 0)
    DasaiPlayer ref;
    ref.start(7, 0);
    configure(true, 9, 0);  // distracted
    CHECK(active());
    CHECK(expressionIndex() == 9);
    configure(false, 9, 0);
    CHECK(!active());

    Adafruit_GFX gfx(128, 64);
    configure(true, 0, 0);
    CHECK(active());
    gfx.fillScreen(0);
    draw(gfx);
    CHECK(gfx.pixelCount() > 1000);  // frame art painted
    configure(false, 0, 0);
    gfx.fillScreen(0);
    draw(gfx);  // inactive draw is a no-op
    CHECK(gfx.pixelCount() == 0);
  }

  // ---- 6. wire vocabulary mirrors the artwork tables ----
  CHECK(ERA_FACE_PACK_COUNT == DASAI_EXPRESSION_COUNT);
  for (uint8_t i = 0; i < ERA_FACE_PACK_COUNT; i++) {
    CHECK(strcmp(ERA_FACE_PACK_NAMES[i], DASAI_EXPRESSION_NAMES[i]) == 0);
  }
  CHECK(eraFacePackIndex("headlights") == 22);
  CHECK(eraFacePackIndex("police") == 21);
  CHECK(eraFacePackIndex("reindx") >= ERA_FACE_PACK_COUNT);

  // ---- 7. config schema: facePack handling ----
  {
    const char* noPack =
        "{\"schemaVersion\":1,\"configVersion\":3,\"theme\":\"classic-dark\"}";
    EraRemoteConfig cfg;
    CHECK(parseEraConfig(noPack, strlen(noPack), &cfg) == ConfigStatus::OK);
    CHECK(cfg.facePackSet == false);
    CHECK(cfg.facePack.enabled == false);
    CHECK(cfg.facePack.index == 0);

    const char* withPack =
        "{\"schemaVersion\":1,\"configVersion\":4,\"theme\":\"classic-dark\","
        "\"facePack\":{\"enabled\":true,\"expression\":\"police\"}}";
    CHECK(parseEraConfig(withPack, strlen(withPack), &cfg) ==
          ConfigStatus::OK);
    CHECK(cfg.facePackSet == true);
    CHECK(cfg.facePack.enabled == true);
    CHECK(cfg.facePack.index == 21);  // "police"

    const char* packOff =
        "{\"schemaVersion\":1,\"configVersion\":5,\"theme\":\"classic-dark\","
        "\"facePack\":{\"enabled\":false,\"expression\":\"default\"}}";
    CHECK(parseEraConfig(packOff, strlen(packOff), &cfg) == ConfigStatus::OK);
    CHECK(cfg.facePackSet == true);
    CHECK(cfg.facePack.enabled == false);
    CHECK(cfg.facePack.index == 0);

    // fail-closed rejections
    struct BadCase {
      const char* json;
    } badCases[] = {
        // unknown expression
        {"{\"schemaVersion\":1,\"configVersion\":6,\"theme\":\"classic-dark\","
         "\"facePack\":{\"enabled\":true,\"expression\":\"zzz\"}}"},
        // non-object facePack
        {"{\"schemaVersion\":1,\"configVersion\":7,\"theme\":\"classic-dark\","
         "\"facePack\":true}"},
        // missing enabled
        {"{\"schemaVersion\":1,\"configVersion\":8,\"theme\":\"classic-dark\","
         "\"facePack\":{\"expression\":\"smile\"}}"},
        // missing expression
        {"{\"schemaVersion\":1,\"configVersion\":9,\"theme\":\"classic-dark\","
         "\"facePack\":{\"enabled\":true}}"},
        // non-boolean enabled
        {"{\"schemaVersion\":1,\"configVersion\":10,\"theme\":\"classic-dark\","
         "\"facePack\":{\"enabled\":1,\"expression\":\"smile\"}}"},
        // non-string expression
        {"{\"schemaVersion\":1,\"configVersion\":11,\"theme\":\"classic-dark\","
         "\"facePack\":{\"enabled\":true,\"expression\":7}}"},
    };
    for (const BadCase& bc : badCases) {
      EraRemoteConfig bad;
      CHECK(parseEraConfig(bc.json, strlen(bc.json), &bad) ==
            ConfigStatus::BAD_FIELD);
    }
  }

  // ---- 8. settings round-trip (face pack fields) ----
  // 0.6.3: OsSettings carries ONLY the resting expression index — the
  // pack is the only face engine (no enable flag, no autoEmotions).
  {
    os::MemorySettingsStore store;
    os::OsSettings s;
    CHECK(!store.load(&s));  // first load = defaults
    CHECK(s.facePackIndex == 0);  // resting face = Default
    s.facePackIndex = 17;
    CHECK(store.save(s));
    os::OsSettings s2;
    CHECK(store.load(&s2));
    CHECK(s2.facePackIndex == 17);
  }

  // ---- 9. P1 regression guard: uint16_t offsets vs the captured
  //         pre-conversion golden (flash optimization audit) ----
  // The per-frame offset tables were narrowed from uint32_t to
  // uint16_t (P1). These checks pin the conversion to the golden
  // capture taken at d635af1 BEFORE the change:
  //   - all 1,361 original uint32_t offsets (dasai_golden_offsets.h;
  //     the golden side intentionally stays uint32_t);
  //   - all 1,336 rendered frames re-decoded with the player's exact
  //     accumulation semantics (buffer zeroed once, deltas applied)
  //     and compared via FNV-1a against the golden bitmaps. The
  //     offline BYTE-EXACT bitmap comparison (every 1,024-byte frame)
  //     is scripts/gen_dasai_data.py verify.
  {
    uint32_t goldenCursor = 0;
    uint32_t frameCursor = 0;
    for (uint8_t c = 0; c < DASAI_EXPRESSION_COUNT; c++) {
      const DasaiClip& clip = DASAI_CLIPS[c];
      const uint16_t entries = dasai_golden::COUNTS[c];
      CHECK(entries == clip.frames + 1);
      for (uint16_t i = 0; i <= clip.frames; i++) {
        // every converted uint16 offset equals its original uint32 value
        CHECK((uint32_t)clip.offs[i] ==
              dasai_golden::OFFSETS[goldenCursor + i]);
      }
      goldenCursor += entries;
      // rendered bitmaps: decode the whole clip exactly like the
      // player and compare each frame's FNV-1a hash to the golden.
      memset(bufA, 0, sizeof(bufA));
      for (uint16_t f = 0; f < clip.frames; f++) {
        CHECK(DasaiPlayer::applyFrame(clip, f, bufA));
        uint32_t h = 2166136261u;  // FNV-1a 32-bit offset basis
        for (size_t i = 0; i < DASAI_FRAME_BUFFER_BYTES; i++) {
          h ^= bufA[i];
          h *= 16777619u;  // FNV-1a 32-bit prime
        }
        CHECK(h == dasai_golden::FRAME_FNV1A[frameCursor + f]);
      }
      frameCursor += clip.frames;
    }
    CHECK(goldenCursor == dasai_golden::OFFSET_COUNT);  // 1,361 offsets
    CHECK(frameCursor == dasai_golden::FRAME_COUNT);    // 1,336 frames
  }

  // 0.6.4 FIX 1: the FacesApp preview/cycle/save flow and the
  // "menu additions" sections were retired with the removed
  // on-device selector app (duplicate face rows removed from
  // navigation). Menu coverage lives in test_menu.cpp (six entries,
  // no face rows); resting-expression selection is wire-only and
  // covered by the era-web and command-parser suites.
}
