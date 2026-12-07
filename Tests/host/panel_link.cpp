// Host test of Application/PanelLinkCore.cpp, the receiver and link state of
// the operator panel link(docs/PROTOCOL.md 6.2 and 6.3). The real class is
// compiled as it is; frames are built with the shared codec. Checks: UP after
// three consecutive frames and not before, STARTUP, timeout and late frames,
// SEQ gaps and wrap, the confirmed view(two consecutive frames must agree,
// safe values after LOST), generation, version mismatch, HELLO, the status
// text, time wrap, and random chunking and noise against a reference run.
// Argument: random seed(default 1).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "PanelLinkCore.h"

static int failures = 0;
#define CHECK(c) do { if(!(c)) { std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while(0)

static uint32_t rng_state = 1u;
static uint32_t Rnd(void)
{
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 17;
  rng_state ^= rng_state << 5;
  return rng_state;
}

static int section_start = 0;
static void Section(const char* name)
{
  std::printf("Panel link %s %s\n", name, (failures == section_start) ? "passed" : "FAILED");
  section_start = failures;
}

// A plausible settled panel: all selectors at position 1, nothing pressed
static panel_status_t Idle(void)
{
  panel_status_t s;
  std::memset(&s, 0, sizeof(s));
  for(uint32_t i = 0u; i < PANEL_SEL_COUNT; i++) s.sel[i] = 1u;
  return s;
}

struct Link
{
  PanelLinkCore core;
  uint8_t seq = 0u;
  uint32_t now = 0u;
  Link() { core.Init(); }
  // One STATUS frame with the next SEQ, received at the current time
  void Status(const panel_status_t& s)
  {
    StatusSeq(s, seq);
    seq++;
  }
  void StatusSeq(const panel_status_t& s, uint8_t sq)
  {
    uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
    uint8_t frame[PANEL_PROTO_MAX_FRAME];
    uint8_t len = panel_status_encode(&s, payload);
    size_t size = panel_frame_build(frame, sizeof(frame), PANEL_TYPE_STATUS, sq, payload, len);
    core.Receive(frame, (uint32_t)size, now);
    core.Check(now);
  }
  void Wait(uint32_t ms)
  {
    now += ms;
    core.Check(now);
  }
  const PanelLinkCore::Snapshot& S() const { return core.Get(); }
};

static void TestStartAndUp(void)
{
  Link l;
  CHECK(!l.S().up);
  CHECK(!l.S().seen);
  CHECK(std::strcmp(PanelLinkCore::StatusText(l.S()), "NO PANEL") == 0);
  for(uint32_t i = 0u; i < PANEL_SEL_COUNT; i++) CHECK(l.S().confirmed.sel[i] == PANEL_SEL_INVALID);
  l.Wait(1000u); // nothing received: no timeout counted, still NO PANEL
  CHECK(l.S().link_losses == 0u);
  panel_status_t s = Idle();
  l.Status(s); l.Wait(5u);
  CHECK(!l.S().up);
  CHECK(std::strcmp(PanelLinkCore::StatusText(l.S()), "PANEL LOST") == 0);
  l.Status(s); l.Wait(5u);
  CHECK(!l.S().up);
  l.Status(s);
  CHECK(l.S().up);
  CHECK(l.S().generation == 1u);
  CHECK(l.S().status_frames == 3u);
  CHECK(std::strcmp(PanelLinkCore::StatusText(l.S()), "PANEL OK") == 0);
  Section("start, UP after three frames");
}

static void TestGapsAndWrap(void)
{
  Link l;
  panel_status_t s = Idle();
  l.Status(s); l.Status(s);
  l.seq++; // one frame lost
  l.Status(s);
  CHECK(!l.S().up);
  l.Status(s);
  CHECK(!l.S().up);
  l.Status(s);
  CHECK(l.S().up);
  // A duplicate SEQ isn't consecutive either
  Link d;
  d.StatusSeq(s, 7u); d.StatusSeq(s, 8u); d.StatusSeq(s, 8u);
  CHECK(!d.S().up);
  // SEQ wraps 255 -> 0 and stays consecutive
  Link w;
  w.seq = 254u;
  w.Status(s); w.Status(s); w.Status(s);
  CHECK(w.S().up);
  CHECK(w.seq == 1u);
  // A lost frame while UP keeps the link UP(only the timeout drops it)
  w.seq++;
  w.Status(s);
  CHECK(w.S().up);
  CHECK(w.S().link_losses == 0u);
  Section("SEQ gaps, duplicates and wrap");
}

static void TestStartup(void)
{
  Link l;
  panel_status_t st = Idle();
  st.flags = PANEL_FLAG_STARTUP;
  for(int i = 0; i < 10; i++) l.Status(st);
  CHECK(!l.S().up);
  CHECK(l.S().startup_frames == 10u);
  panel_status_t s = Idle();
  l.Status(s); l.Status(s);
  CHECK(!l.S().up);
  l.Status(s);
  CHECK(l.S().up);
  // STARTUP while UP: LOST on that one frame(the panel restarted)
  l.Status(st);
  CHECK(!l.S().up);
  CHECK(l.S().link_losses == 1u);
  l.Status(s); l.Status(s); l.Status(s);
  CHECK(l.S().up);
  CHECK(l.S().generation == 2u);
  Section("STARTUP frames");
}

static void TestTimeout(void)
{
  Link l;
  panel_status_t s = Idle();
  l.Status(s); l.Status(s); l.Status(s);
  CHECK(l.S().up);
  l.Wait(PanelLinkCore::TIMEOUT_MS - 1u);
  CHECK(l.S().up);
  l.Wait(1u);
  CHECK(!l.S().up);
  CHECK(l.S().link_losses == 1u);
  // Frames resume: three again before UP, new generation
  l.Status(s); l.Status(s);
  CHECK(!l.S().up);
  l.Status(s);
  CHECK(l.S().up);
  CHECK(l.S().generation == 2u);
  // A late frame that arrives after the timeout but before Check() runs is
  // not paired with the one before it, even with the next SEQ
  Link m;
  m.Status(s); m.Status(s); m.Status(s);
  m.now += PanelLinkCore::TIMEOUT_MS; // no Check() in between
  panel_status_t moved = s;
  moved.sel[PANEL_SEL_AXIS] = 2u;
  m.Status(moved);
  CHECK(!m.S().up);
  CHECK(m.S().link_losses == 1u);
  CHECK(m.S().confirmed.sel[PANEL_SEL_AXIS] == PANEL_SEL_INVALID);
  // Time wrap: the unsigned difference still works
  Link w;
  w.now = 0xFFFFFFF0u;
  w.Status(s); w.Status(s); w.Status(s);
  CHECK(w.S().up);
  w.Wait(50u);
  CHECK(w.S().up);
  w.Status(s);
  w.Wait(PanelLinkCore::TIMEOUT_MS - 1u);
  CHECK(w.S().up);
  w.Wait(1u);
  CHECK(!w.S().up);
  // Configured timeout(PANEL_TIMEOUT_MS), clamped, kept by Init()
  Link c;
  c.core.SetTimeout(300u);
  CHECK(c.core.GetTimeout() == 300u);
  c.core.Init();
  CHECK(c.core.GetTimeout() == 300u);
  c.Status(s); c.Status(s); c.Status(s);
  c.Wait(299u);
  CHECK(c.S().up);
  c.Wait(1u);
  CHECK(!c.S().up);
  c.core.SetTimeout(1u);
  CHECK(c.core.GetTimeout() == PanelLinkCore::TIMEOUT_MIN_MS);
  c.core.SetTimeout(100000u);
  CHECK(c.core.GetTimeout() == PanelLinkCore::TIMEOUT_MAX_MS);
  Section("timeout, late frame, time wrap, configured timeout");
}

static void TestConfirm(void)
{
  Link l;
  panel_status_t s = Idle();
  s.buttons = 0x0001u;
  s.sel[PANEL_SEL_MODE] = 3u;
  // First frame after LOST: commands start safe, baselines from the frame
  s.press_cnt[4] = 17u;
  s.mpg_count = -1234;
  l.Status(s);
  CHECK(l.S().confirmed.buttons == 0u);
  CHECK(l.S().confirmed.sel[PANEL_SEL_MODE] == PANEL_SEL_INVALID);
  CHECK(l.S().confirmed.press_cnt[4] == 17u);
  CHECK(l.S().confirmed.mpg_count == -1234);
  CHECK(l.S().latest.sel[PANEL_SEL_MODE] == 3u);
  // Second, equal frame confirms
  l.Status(s);
  CHECK(l.S().confirmed.buttons == 0x0001u);
  CHECK(l.S().confirmed.sel[PANEL_SEL_MODE] == 3u);
  l.Status(s);
  CHECK(l.S().up);
  // A change shows in latest at once, in confirmed only with the next frame
  panel_status_t c = s;
  c.sel[PANEL_SEL_MODE] = 4u;
  c.buttons = 0x0003u;
  c.press_cnt[1] = 1u;
  l.Status(c);
  CHECK(l.S().latest.sel[PANEL_SEL_MODE] == 4u);
  CHECK(l.S().confirmed.sel[PANEL_SEL_MODE] == 3u);
  CHECK(l.S().confirmed.buttons == 0x0001u);
  CHECK(l.S().confirmed.press_cnt[1] == 0u);
  l.Status(c);
  CHECK(l.S().confirmed.sel[PANEL_SEL_MODE] == 4u);
  CHECK(l.S().confirmed.buttons == 0x0003u);
  CHECK(l.S().confirmed.press_cnt[1] == 1u);
  // Per bit: bit 1 flickers, bit 2 rises steadily - only bit 2 follows
  panel_status_t a = c; a.buttons = 0x0005u; // bit 1 off, bit 2 on
  panel_status_t b = c; b.buttons = 0x0007u; // bit 1 on,  bit 2 on
  l.Status(a); l.Status(b);
  CHECK(l.S().confirmed.buttons == 0x0007u);
  l.Status(a);
  CHECK(l.S().confirmed.buttons == 0x0007u); // bit 1 disagreed: kept
  l.Status(a);
  CHECK(l.S().confirmed.buttons == 0x0005u);
  // A value seen in two frames with a gap between isn't confirmed
  panel_status_t g = a;
  g.sel[PANEL_SEL_FEED] = 4u;
  l.Status(g);
  l.seq++;
  l.Status(g);
  CHECK(l.S().confirmed.sel[PANEL_SEL_FEED] == 1u);
  l.Status(g);
  CHECK(l.S().confirmed.sel[PANEL_SEL_FEED] == 4u);
  // INVALID is confirmed like any value
  panel_status_t inv = g;
  inv.sel[PANEL_SEL_AXIS] = PANEL_SEL_INVALID;
  l.Status(inv); l.Status(inv);
  CHECK(l.S().confirmed.sel[PANEL_SEL_AXIS] == PANEL_SEL_INVALID);
  // After LOST the confirmed commands are safe again
  l.Wait(PanelLinkCore::TIMEOUT_MS);
  CHECK(!l.S().up);
  l.Status(g);
  CHECK(l.S().confirmed.buttons == 0u);
  CHECK(l.S().confirmed.sel[PANEL_SEL_FEED] == PANEL_SEL_INVALID);
  Section("confirmed view");
}

static void TestFlagsTextHello(void)
{
  Link l;
  panel_status_t s = Idle();
  s.flags = PANEL_FLAG_SIM;
  l.Status(s); l.Status(s); l.Status(s);
  CHECK(std::strcmp(PanelLinkCore::StatusText(l.S()), "PANEL SIM") == 0);
  s.flags = PANEL_FLAG_SIM | PANEL_FLAG_INPUT_FAULT;
  l.Status(s);
  CHECK(l.S().up); // a fault is for the reader to act on, the link stays UP
  CHECK(std::strcmp(PanelLinkCore::StatusText(l.S()), "PANEL FLT") == 0);
  // HELLO is stored and doesn't count as a STATUS
  panel_hello_t h = {PANEL_PROTO_REVISION, 0u, 1u, 0u, 0xBEEFu, PANEL_RESET_PIN};
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  size_t size = panel_frame_build(frame, sizeof(frame), PANEL_TYPE_HELLO, l.seq++, payload,
                                  panel_hello_encode(&h, payload));
  uint32_t before = l.S().status_frames;
  l.core.Receive(frame, (uint32_t)size, l.now);
  CHECK(l.S().have_hello);
  CHECK(l.S().hello.config_crc == 0xBEEFu);
  CHECK(l.S().hello.fw_minor == 1u);
  CHECK(l.S().status_frames == before);
  // Every text fits the status box
  const char* texts[] = {"NO PANEL", "PANEL LOST", "PANEL OK", "PANEL SIM", "PANEL FLT", "PANEL VER?"};
  for(const char* t : texts) CHECK(std::strlen(t) <= PanelLinkCore::STATUS_TEXT_LEN);
  Section("flags, status text, HELLO");
}

static void TestVersionMismatch(void)
{
  Link l;
  panel_status_t s = Idle();
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  size_t size = panel_frame_build(frame, sizeof(frame), PANEL_TYPE_STATUS, 0u, payload,
                                  panel_status_encode(&s, payload));
  frame[1] = PANEL_PROTO_VERSION + 1u; // a panel with another protocol version
  for(uint32_t i = 0u; i < PanelLinkCore::MISMATCH_ERRORS - 1u; i++) l.core.Receive(frame, (uint32_t)size, 0u);
  CHECK(!l.S().version_mismatch); // two could be noise
  l.core.Receive(frame, (uint32_t)size, 0u);
  CHECK(l.S().version_mismatch);
  CHECK(!l.S().up);
  CHECK(std::strcmp(PanelLinkCore::StatusText(l.S()), "PANEL VER?") == 0);
  // A valid frame clears it
  l.Status(s);
  CHECK(!l.S().version_mismatch);
  Section("version mismatch");
}

// Random chunking and noise between frames give the same frames as a clean run
static void TestChunkingAndNoise(uint32_t seed)
{
  rng_state = seed;
  for(uint32_t run = 0u; run < 200u; run++)
  {
    PanelLinkCore clean, noisy;
    clean.Init();
    noisy.Init();
    uint8_t stream[64u * 1024u];
    size_t len = 0u;
    uint8_t seq = (uint8_t)Rnd();
    panel_status_t s = Idle();
    for(uint32_t f = 0u; f < 100u; f++)
    {
      if((Rnd() % 4u) == 0u) s.sel[Rnd() % PANEL_SEL_COUNT] = (uint8_t)(1u + Rnd() % 3u);
      if((Rnd() % 4u) == 0u) s.buttons = (uint16_t)(Rnd() & PANEL_BUTTONS_MASK);
      s.mpg_count += (int32_t)(Rnd() % 9u) - 4;
      uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
      uint8_t frame[PANEL_PROTO_MAX_FRAME];
      size_t size = panel_frame_build(frame, sizeof(frame), PANEL_TYPE_STATUS, seq++, payload,
                                      panel_status_encode(&s, payload));
      clean.Receive(frame, (uint32_t)size, f * 5u);
      // Noise before the frame: no SOF in it, so it can't eat the frame
      uint32_t noise = Rnd() % 8u;
      for(uint32_t n = 0u; n < noise; n++)
      {
        uint8_t b = (uint8_t)Rnd();
        stream[len++] = (b == PANEL_PROTO_SOF) ? 0x00u : b;
      }
      std::memcpy(&stream[len], frame, size);
      len += size;
    }
    // Feed in random chunks, all at time 0 so no timeout interferes
    size_t pos = 0u;
    while(pos < len)
    {
      size_t chunk = 1u + Rnd() % 40u;
      if(chunk > len - pos) chunk = len - pos;
      noisy.Receive(&stream[pos], (uint32_t)chunk, 0u);
      pos += chunk;
    }
    const PanelLinkCore::Snapshot& a = clean.Get();
    const PanelLinkCore::Snapshot& b = noisy.Get();
    CHECK(a.up && b.up);
    CHECK(a.status_frames == b.status_frames);
    CHECK(std::memcmp(&a.latest, &b.latest, sizeof(a.latest)) == 0);
    CHECK(std::memcmp(&a.confirmed, &b.confirmed, sizeof(a.confirmed)) == 0);
    CHECK(b.rx.err_crc == 0u);
  }
  // Pure noise never brings the link UP
  PanelLinkCore n;
  n.Init();
  for(uint32_t i = 0u; i < 200000u; i++)
  {
    uint8_t b = (uint8_t)Rnd();
    if((Rnd() % 4u) == 0u) b = PANEL_PROTO_SOF;
    if((Rnd() % 8u) == 0u) b = PANEL_PROTO_VERSION;
    n.Receive(&b, 1u, i / 10u);
    n.Check(i / 10u);
    CHECK(!n.Get().up);
  }
  Section("chunking and noise");
}

int main(int argc, char** argv)
{
  uint32_t seed = (argc > 1) ? (uint32_t)std::strtoul(argv[1], nullptr, 0) : 1u;
  if(seed == 0u) seed = 1u;
  TestStartAndUp();
  TestGapsAndWrap();
  TestStartup();
  TestTimeout();
  TestConfirm();
  TestFlagsTextHello();
  TestVersionMismatch();
  TestChunkingAndNoise(seed);
  if(failures != 0)
  {
    std::printf("Panel link: %d checks FAILED\n", failures);
    return 1;
  }
  std::printf("Panel link: all tests passed(seed %u)\n", seed);
  return 0;
}
