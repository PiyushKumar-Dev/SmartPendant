// Host test of Application/PanelProtocol.h, the operator panel link codec that
// PanelMCU(C11) and SmartPendant(C++) share. run.py compiles this file twice,
// as C11 and as C++17, with sanitizers and strict warnings, so the header is
// checked in both languages. Checks the byte layout against fixed vectors(the
// examples in docs/PROTOCOL.md), round trips, every single-bit error, every
// truncation, resync through noise, sequence accounting, overflow, and that
// random noise never produces a frame. Argument: first random seed(default 1).
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PanelProtocol.h"

static int failures = 0;
#define CHECK(c) do { if(!(c)) { printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while(0)

// ***   Deterministic random numbers(xorshift32)   ****************************
static uint32_t rng_state = 1u;
static uint32_t Rnd(void)
{
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 17;
  rng_state ^= rng_state << 5;
  return rng_state;
}
static uint8_t RndByte(void) { return (uint8_t)(Rnd() >> 24); }
static uint32_t RndBelow(uint32_t n) { return Rnd() % n; }

// ***   Receiver harness   ****************************************************
// Feeds bytes as the firmware must: panel_rx_get() until false after every
// panel_rx_put(). Collects the frames and checks the byte accounting.
#define MAX_FRAMES 4096
static panel_frame_t got[MAX_FRAMES];
static size_t got_cnt = 0u;
static uint64_t bytes_in = 0u;
static uint64_t bytes_out = 0u; // in delivered frames

static void Feed(panel_rx_t* rx, const uint8_t* data, size_t len)
{
  for(size_t i = 0u; i < len; i++)
  {
    panel_frame_t f;
    CHECK(panel_rx_put(rx, data[i]));
    bytes_in++;
    while(panel_rx_get(rx, &f))
    {
      if(got_cnt < MAX_FRAMES) got[got_cnt] = f;
      got_cnt++;
      bytes_out += (uint64_t)PANEL_PROTO_OVERHEAD + f.len;
    }
    CHECK(rx->count < PANEL_STATUS_LEN + PANEL_PROTO_OVERHEAD); // the contract keeps the buffer short
  }
}

// Prints the result of one test section; failures counts across sections
static int section_start = 0;
static void Section(const char* name)
{
  printf("Panel protocol %s %s\n", name, (failures == section_start) ? "passed" : "FAILED");
  section_start = failures;
}

static void ResetHarness(panel_rx_t* rx)
{
  panel_rx_init(rx);
  got_cnt = 0u;
  bytes_in = 0u;
  bytes_out = 0u;
}

// Every byte is in a frame, skipped, refused or still buffered
static void CheckAccounting(const panel_rx_t* rx)
{
  CHECK(bytes_in == bytes_out + rx->stats.bytes_skipped + rx->stats.overflow + rx->count);
  CHECK(rx->stats.frames_ok == got_cnt);
}

// ***   Frame helpers   *******************************************************
static void RandomStatus(panel_status_t* s)
{
  memset(s, 0, sizeof(*s));
  s->buttons = Rnd() & PANEL_BUTTONS_MASK;
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++) s->press_cnt[i] = RndByte();
  for(uint_fast8_t i = 0u; i < PANEL_SEL_COUNT; i++)
  {
    // Mostly valid positions, sometimes the invalid marker
    s->sel[i] = (RndBelow(8u) == 0u) ? (uint8_t)PANEL_SEL_INVALID
                                     : (uint8_t)(1u + RndBelow(panel_sel_positions(i)));
  }
  s->mpg_count = (int32_t)Rnd();
  s->flags = (uint8_t)(Rnd() & PANEL_FLAGS_MASK);
}

static bool StatusEqual(const panel_status_t* a, const panel_status_t* b)
{
  return (a->buttons == b->buttons) && (memcmp(a->press_cnt, b->press_cnt, sizeof(a->press_cnt)) == 0) &&
         (memcmp(a->sel, b->sel, sizeof(a->sel)) == 0) && (a->mpg_count == b->mpg_count) && (a->flags == b->flags);
}

static size_t BuildStatus(uint8_t* out, uint8_t seq, const panel_status_t* s)
{
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
  uint8_t len = panel_status_encode(s, payload);
  return panel_frame_build(out, PANEL_PROTO_MAX_FRAME, PANEL_TYPE_STATUS, seq, payload, len);
}

// ***   Fixed vectors: also the examples in docs/PROTOCOL.md   ***************
static const uint8_t status_vector[] = {
  0xA5, 0x02, 0x01, 0x10, 0x20, 0x20, 0x01, 0x04, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x01, 0x03, 0x0A, 0x02, 0x0B,
  0xFE, 0xFF, 0xFF, 0xFF, 0x00, 0x89, 0xF8};
static const uint8_t hello_vector[] = {
  0xA5, 0x02, 0x02, 0x00, 0x07, 0x01, 0x00, 0x01, 0x00, 0x34, 0x12, 0x03, 0x09, 0x33};

static void VectorTests(void)
{
  const uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(panel_crc16(check, sizeof(check)) == 0x29B1u);
  CHECK(PANEL_PROTO_MAX_FRAME == 39u);
  CHECK(panel_payload_len(PANEL_TYPE_STATUS) == 32u);
  CHECK(panel_payload_len(PANEL_TYPE_HELLO) == 7u);
  CHECK(panel_payload_len(PANEL_TYPE_LEDS) == 0u);
  CHECK(panel_payload_len(0x00u) == 0u);
  CHECK(panel_payload_len(0xFFu) == 0u);
  CHECK(PANEL_BTN_COUNT == 19);
  CHECK(PANEL_PROTO_VERSION == 2u);
  CHECK(PANEL_PENDANT_MASK == (((1u << 7) - 1u) << PANEL_BTN_P1));
  CHECK(PANEL_SEL_COUNT == 5);
  CHECK(panel_sel_positions(PANEL_SEL_COUNT) == 0u);

  // STATUS: Jog+, Feed Hold and P7 held, press counts 0..18, X, Jog mode,
  // feed 100 %, rapid/step position 2, spindle 100 %, MPG -2, no flags
  panel_status_t s;
  memset(&s, 0, sizeof(s));
  s.buttons = (1u << PANEL_BTN_JOG_PLUS) | (1u << PANEL_BTN_FEED_HOLD) | (1u << PANEL_BTN_P7);
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++) s.press_cnt[i] = (uint8_t)i;
  s.sel[PANEL_SEL_AXIS] = 1u;
  s.sel[PANEL_SEL_MODE] = 3u;
  s.sel[PANEL_SEL_FEED] = 10u;
  s.sel[PANEL_SEL_RAPID_STEP] = 2u;
  s.sel[PANEL_SEL_SPINDLE] = 11u;
  s.mpg_count = -2;
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  CHECK(BuildStatus(frame, 0x10u, &s) == sizeof(status_vector));
  CHECK(memcmp(frame, status_vector, sizeof(status_vector)) == 0);

  panel_hello_t h;
  h.proto_rev = 1u;
  h.fw_major = 0u;
  h.fw_minor = 1u;
  h.fw_patch = 0u;
  h.config_crc = 0x1234u;
  h.reset_cause = PANEL_RESET_POWER | PANEL_RESET_PIN;
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
  uint8_t len = panel_hello_encode(&h, payload);
  CHECK(len == PANEL_HELLO_LEN);
  CHECK(panel_frame_build(frame, sizeof(frame), PANEL_TYPE_HELLO, 0u, payload, len) == sizeof(hello_vector));
  CHECK(memcmp(frame, hello_vector, sizeof(hello_vector)) == 0);

  // Receive both vectors back to back and decode them
  panel_rx_t rx;
  ResetHarness(&rx);
  Feed(&rx, status_vector, sizeof(status_vector));
  Feed(&rx, hello_vector, sizeof(hello_vector));
  CHECK(got_cnt == 2u);
  if(got_cnt == 2u)
  {
    panel_status_t d;
    panel_hello_t dh;
    CHECK(got[0].type == PANEL_TYPE_STATUS && got[0].seq == 0x10u && got[0].len == PANEL_STATUS_LEN);
    CHECK(panel_status_decode(got[0].payload, got[0].len, &d));
    CHECK(StatusEqual(&d, &s));
    CHECK(got[1].type == PANEL_TYPE_HELLO && got[1].seq == 0u);
    CHECK(panel_hello_decode(got[1].payload, got[1].len, &dh));
    CHECK(dh.proto_rev == 1u && dh.fw_minor == 1u && dh.config_crc == 0x1234u && dh.reset_cause == 0x03u);
  }
  CheckAccounting(&rx);
  Section("vector tests");
}

// ***   Builder and decoder edge cases   **************************************
static void EdgeTests(void)
{
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
  uint8_t frame[PANEL_PROTO_MAX_FRAME + 4u];
  memset(payload, 0, sizeof(payload));

  // The builder refuses unknown types, wrong lengths and short buffers
  CHECK(panel_frame_build(frame, sizeof(frame), PANEL_TYPE_LEDS, 0u, payload, 1u) == 0u);
  CHECK(panel_frame_build(frame, sizeof(frame), 0x00u, 0u, payload, 0u) == 0u);
  CHECK(panel_frame_build(frame, sizeof(frame), PANEL_TYPE_STATUS, 0u, payload, 31u) == 0u);
  CHECK(panel_frame_build(frame, sizeof(frame), PANEL_TYPE_STATUS, 0u, payload, 33u) == 0u);
  CHECK(panel_frame_build(frame, 38u, PANEL_TYPE_STATUS, 0u, payload, 32u) == 0u);
  CHECK(panel_frame_build(frame, 39u, PANEL_TYPE_STATUS, 0u, payload, 32u) == 39u);

  // Decoders refuse wrong lengths
  panel_status_t s;
  panel_hello_t h;
  CHECK(!panel_status_decode(payload, 31u, &s));
  CHECK(!panel_status_decode(payload, 33u, &s));
  CHECK(!panel_status_decode(payload, 24u, &s)); // a VER 1 STATUS
  CHECK(!panel_hello_decode(payload, 6u, &h));
  CHECK(!panel_hello_decode(payload, 8u, &h));

  // Positions outside 1..n, 0 included, decode as invalid; reserved bits are ignored
  memset(payload, 0, sizeof(payload));
  payload[2] = 0xF8u;                  // reserved button bits 19-23
  payload[22] = 0u;                    // axis 0
  payload[23] = 9u;                    // mode 9 of 8
  payload[24] = 16u;                   // feed 16 of 16: valid
  payload[25] = 5u;                    // rapid/step 5 of 4
  payload[26] = 0xFFu;                 // spindle invalid marker
  payload[31] = 0xF8u;                 // SIM and the reserved flag bits
  CHECK(panel_status_decode(payload, PANEL_STATUS_LEN, &s));
  CHECK(s.buttons == 0u);
  CHECK(s.sel[PANEL_SEL_AXIS] == PANEL_SEL_INVALID);
  CHECK(s.sel[PANEL_SEL_MODE] == PANEL_SEL_INVALID);
  CHECK(s.sel[PANEL_SEL_FEED] == 16u);
  CHECK(s.sel[PANEL_SEL_RAPID_STEP] == PANEL_SEL_INVALID);
  CHECK(s.sel[PANEL_SEL_SPINDLE] == PANEL_SEL_INVALID);
  CHECK(s.flags == PANEL_FLAG_SIM);
  for(uint_fast8_t sel = 0u; sel < PANEL_SEL_COUNT; sel++)
  {
    for(unsigned p = 0u; p < 256u; p++)
    {
      uint8_t r = panel_sel_check(sel, (uint8_t)p);
      bool in_range = (p >= 1u) && (p <= panel_sel_positions(sel));
      CHECK(in_range ? (r == (uint8_t)p) : (r == PANEL_SEL_INVALID));
    }
  }

  // The encoder never puts an out-of-range value or a reserved bit on the wire
  memset(&s, 0, sizeof(s));
  s.buttons = 0xFFFFFFFFu;
  s.sel[PANEL_SEL_AXIS] = 9u;
  s.sel[PANEL_SEL_RAPID_STEP] = 0u;
  s.flags = 0xFFu;
  CHECK(panel_status_encode(&s, payload) == PANEL_STATUS_LEN);
  CHECK(payload[0] == 0xFFu && payload[1] == 0xFFu && payload[2] == 0x07u);
  CHECK(payload[22] == PANEL_SEL_INVALID && payload[25] == PANEL_SEL_INVALID);
  CHECK(payload[31] == PANEL_FLAGS_MASK);

  // A bad header is rejected as soon as the byte that makes it bad arrives,
  // not when a whole frame's worth of bytes has come in
  panel_rx_t rx;
  const uint8_t bad_ver[] = {PANEL_PROTO_SOF, 0x01u}; // a VER 1 panel
  const uint8_t bad_type[] = {PANEL_PROTO_SOF, PANEL_PROTO_VERSION, 0x03u};
  const uint8_t bad_len[] = {PANEL_PROTO_SOF, PANEL_PROTO_VERSION, PANEL_TYPE_STATUS, 0x00u, PANEL_HELLO_LEN};
  ResetHarness(&rx);
  Feed(&rx, bad_ver, sizeof(bad_ver));
  CHECK(rx.count == 0u && rx.stats.err_version == 1u);
  Feed(&rx, bad_type, sizeof(bad_type));
  CHECK(rx.count == 0u && rx.stats.err_header == 1u);
  Feed(&rx, bad_len, sizeof(bad_len));
  CHECK(rx.count == 0u && rx.stats.err_header == 2u);
  CHECK(rx.stats.err_crc == 0u && got_cnt == 0u);
  CheckAccounting(&rx);

  // A whole STATUS of a VER 1 panel(the old vector): no frame, only err_version
  static const uint8_t ver1_status[] = {
    0xA5, 0x01, 0x01, 0x10, 0x18, 0x20, 0x01, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
    0x09, 0x0A, 0x0B, 0x01, 0x03, 0x0A, 0x02, 0x0B, 0xFE, 0xFF, 0xFF, 0xFF, 0x00, 0x54, 0xBB};
  ResetHarness(&rx);
  for(unsigned n = 0u; n < 10u; n++) Feed(&rx, ver1_status, sizeof(ver1_status));
  CHECK(got_cnt == 0u && rx.stats.err_version == 10u && rx.stats.frames_ok == 0u);
  CheckAccounting(&rx);

  // Wrap-safe differences
  CHECK(panel_mpg_delta(INT32_MIN + 5, INT32_MAX - 4) == 10);
  CHECK(panel_mpg_delta(INT32_MAX - 4, INT32_MIN + 5) == -10);
  CHECK(panel_mpg_delta(7, 7) == 0);
  CHECK(panel_press_delta(2u, 254u) == 4u);
  CHECK(panel_press_delta(9u, 9u) == 0u);
  Section("edge case tests");
}

// ***   Round trips with random content and sequence accounting   ***********
static void RoundTripTests(void)
{
  static panel_status_t sent[2000];
  panel_rx_t rx;
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  ResetHarness(&rx);
  for(unsigned n = 0u; n < 2000u; n++)
  {
    RandomStatus(&sent[n]);
    size_t size = BuildStatus(frame, (uint8_t)n, &sent[n]);
    CHECK(size == 39u);
    size_t before = got_cnt;
    Feed(&rx, frame, size);
    CHECK(got_cnt == before + 1u); // delivered as soon as its last byte arrives
  }
  CHECK(got_cnt == 2000u);
  for(unsigned n = 0u; (n < 2000u) && (n < got_cnt); n++)
  {
    panel_status_t d;
    CHECK(panel_status_decode(got[n].payload, got[n].len, &d) && StatusEqual(&d, &sent[n]));
    CHECK(got[n].seq == (uint8_t)n);
  }
  CHECK(rx.stats.seq_lost == 0u); // 255 -> 0 is not a gap
  CheckAccounting(&rx);

  // Gaps: 0, 1, 4, 5 is two frames lost
  ResetHarness(&rx);
  panel_status_t s;
  RandomStatus(&s);
  const uint8_t seqs[] = {0u, 1u, 4u, 5u};
  for(size_t i = 0u; i < sizeof(seqs); i++)
  {
    size_t size = BuildStatus(frame, seqs[i], &s);
    Feed(&rx, frame, size);
  }
  CHECK(got_cnt == 4u);
  CHECK(rx.stats.seq_lost == 2u);
  CheckAccounting(&rx);
  Section("round trip and sequence tests");
}

// ***   Every single-bit error, every truncation   ***************************
static void CorruptionTests(void)
{
  panel_rx_t rx;
  panel_status_t s, next, d;
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  uint8_t good[PANEL_PROTO_MAX_FRAME];
  unsigned cases = 0u;
  unsigned crc_chance = 0u;
  for(unsigned round = 0u; round < 50u; round++)
  {
    RandomStatus(&s);
    RandomStatus(&next);
    size_t size = BuildStatus(frame, (uint8_t)round, &s);
    size_t good_size = BuildStatus(good, (uint8_t)(round + 1u), &next);

    // A flipped bit anywhere: that frame is lost, the next one arrives intact
    for(size_t bit = 0u; bit < size * 8u; bit++)
    {
      uint8_t bad[PANEL_PROTO_MAX_FRAME];
      memcpy(bad, frame, size);
      bad[bit / 8u] = (uint8_t)(bad[bit / 8u] ^ (1u << (bit % 8u)));
      ResetHarness(&rx);
      Feed(&rx, bad, size);
      Feed(&rx, good, good_size);
      CHECK(got_cnt == 1u);
      if(got_cnt == 1u)
      {
        CHECK(panel_status_decode(got[0].payload, got[0].len, &d) && StatusEqual(&d, &next));
      }
      CheckAccounting(&rx);
      cases++;
    }

    // Cut off after any number of bytes: lost, the next one arrives intact
    for(size_t cut = 1u; cut < size; cut++)
    {
      ResetHarness(&rx);
      Feed(&rx, frame, cut);
      Feed(&rx, good, good_size);
      CHECK(got_cnt == 1u);
      if(got_cnt == 1u)
      {
        // Cut by its last byte, when that CRC byte is 0xA5: the next frame's
        // SOF completes it, so the frame really sent arrives, unchanged, and
        // the next one is lost(1 frame in 256). Any other result is a bug.
        bool merged = (cut == size - 1u) && (frame[size - 1u] == PANEL_PROTO_SOF);
        bool ok = panel_status_decode(got[0].payload, got[0].len, &d) && StatusEqual(&d, merged ? &s : &next);
        // The cut frame's bytes and the start of the next one can also pass
        // the CRC by chance(CRC-16: 1 in 65536, as in the noise test): then
        // the delivered payload is exactly those bytes. Counted, must be rare.
        uint8_t joined[PANEL_PROTO_MAX_FRAME];
        memcpy(joined, frame, cut);
        memcpy(&joined[cut], good, size - cut);
        if(!ok && (memcmp(got[0].payload, &joined[PANEL_PROTO_HEADER_SIZE], PANEL_STATUS_LEN) == 0))
        {
          crc_chance++;
          ok = true;
        }
        CHECK(ok);
      }
      CheckAccounting(&rx);
      cases++;
    }

    // A byte dropped from the middle: lost, the next one arrives intact
    for(size_t gap = 0u; gap < size; gap++)
    {
      uint8_t bad[PANEL_PROTO_MAX_FRAME];
      memcpy(bad, frame, gap);
      memcpy(&bad[gap], &frame[gap + 1u], size - gap - 1u);
      ResetHarness(&rx);
      Feed(&rx, bad, size - 1u);
      Feed(&rx, good, good_size);
      CHECK(got_cnt == 1u);
      CheckAccounting(&rx);
      cases++;
    }
  }
  printf("Panel protocol corruption: %u cases, %u passed the CRC by chance(expected about %u)\n", cases, crc_chance,
         cases / 65536u);
  CHECK(crc_chance < 1u + cases / 1000u);
  Section("corruption tests");
}

// ***   Frames hidden in noise, and noise alone   ******************************
// Noise is biased towards bytes that start a plausible header, so the
// receiver's rescanning is exercised, not only its SOF search.
static uint8_t NoiseByte(void)
{
  uint32_t r = RndBelow(8u);
  return (r == 0u) ? (uint8_t)PANEL_PROTO_SOF : (r == 1u) ? (uint8_t)PANEL_PROTO_VERSION
                                                          : (r == 2u) ? (uint8_t)PANEL_STATUS_LEN : RndByte();
}

static void NoiseTests(void)
{
  static panel_status_t sent[MAX_FRAMES];
  panel_rx_t rx;
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  uint8_t noise[64];

  // Valid frames with noise between them: all arrive, in order, unchanged
  ResetHarness(&rx);
  unsigned n_sent = 0u;
  for(unsigned n = 0u; n < 1000u; n++)
  {
    size_t noise_len = RndBelow(40u);
    for(size_t i = 0u; i < noise_len; i++) noise[i] = NoiseByte();
    Feed(&rx, noise, noise_len);
    RandomStatus(&sent[n_sent]);
    size_t size = BuildStatus(frame, (uint8_t)n, &sent[n_sent]);
    n_sent++;
    Feed(&rx, frame, size);
  }
  CHECK(got_cnt == n_sent);
  for(unsigned i = 0u; (i < n_sent) && (i < got_cnt); i++)
  {
    panel_status_t d;
    CHECK(panel_status_decode(got[i].payload, got[i].len, &d) && StatusEqual(&d, &sent[i]));
  }
  CheckAccounting(&rx);

  // Biased noise alone: header checks reject it before the CRC does
  ResetHarness(&rx);
  for(unsigned n = 0u; n < 4000000u; n++)
  {
    uint8_t b = NoiseByte();
    Feed(&rx, &b, 1u);
  }
  CHECK(got_cnt == 0u);
  CheckAccounting(&rx);

  // Plausible headers with random payload and CRC: only the CRC stands
  // between this and a false frame. CRC-16 lets about 1 in 65536 through;
  // a broken check would let most through.
  ResetHarness(&rx);
  unsigned candidates = 300000u;
  for(unsigned n = 0u; n < candidates; n++)
  {
    uint8_t fake[PANEL_PROTO_MAX_FRAME];
    fake[0] = PANEL_PROTO_SOF;
    fake[1] = PANEL_PROTO_VERSION;
    fake[2] = PANEL_TYPE_STATUS;
    fake[3] = RndByte();
    fake[4] = PANEL_STATUS_LEN;
    for(size_t i = 5u; i < 39u; i++) fake[i] = RndByte();
    Feed(&rx, fake, 39u);
  }
  printf("Panel protocol noise: %u false frames from %u plausible headers with random CRC(expected about %u)\n",
         (unsigned)got_cnt, candidates, candidates / 65536u);
  CHECK(got_cnt < candidates / 1000u);
  CheckAccounting(&rx);
  Section("noise tests");
}

// ***   Buffer overflow when the caller doesn't drain   **********************
static void OverflowTests(void)
{
  panel_rx_t rx;
  panel_frame_t f;
  panel_status_t s;
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  panel_rx_init(&rx);
  unsigned refused = 0u;
  for(unsigned i = 0u; i < 100u; i++)
  {
    if(!panel_rx_put(&rx, PANEL_PROTO_SOF)) refused++;
  }
  CHECK(refused == 100u - PANEL_PROTO_MAX_FRAME);
  CHECK(rx.stats.overflow == refused);
  while(panel_rx_get(&rx, &f)) { }
  CHECK(rx.count == 1u); // the last SOF waits for its VER
  // Recovers without a reset: a valid frame afterwards arrives
  RandomStatus(&s);
  size_t size = BuildStatus(frame, 0u, &s);
  got_cnt = 0u;
  Feed(&rx, frame, size);
  CHECK(got_cnt == 1u);
  Section("overflow tests");
}

int main(int argc, char** argv)
{
  rng_state = (argc > 1) ? (uint32_t)strtoul(argv[1], NULL, 10) : 1u;
  if(rng_state == 0u) rng_state = 1u;
  printf("Panel protocol seed %u\n", (unsigned)rng_state);
  VectorTests();
  EdgeTests();
  RoundTripTests();
  CorruptionTests();
  NoiseTests();
  OverflowTests();
  if(failures != 0)
  {
    printf("Panel protocol: %d checks FAILED\n", failures);
    return 1;
  }
  printf("Panel protocol tests passed\n");
  return 0;
}
