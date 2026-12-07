// Host test of Application/PanelCtrl.cpp(M5: the non-motion part of
// docs/MODES.md) against a simulated grblHAL controller. The controller takes
// the real-time bytes the way grblHAL does(protocol.c): toggles flip flags
// shown in Pn:, overrides step and clamp, coolant toggles only in IDLE, RUN
// and HOLD, and a byte for a switch the controller has itself is not taken.
// A status report every 100 ms, Ov: on a change and every 10th report.
// Checks the gates, frame trust, presses, every closed loop including the
// give-up paths, the messages, and a random run against invariants.
// Argument: random seed(default 1).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "PanelCtrl.h"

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
  std::printf("Panel ctrl %s %s\n", name, (failures == section_start) ? "passed" : "FAILED");
  section_start = failures;
}

// *****************************************************************************
// ***   Simulated controller   ************************************************
// *****************************************************************************
struct Machine : public IPanelMachine
{
  // Controller side
  State state = ST_IDLE;
  bool in_control = true;
  uint32_t error = 0u;
  bool program_running = false;
  bool signals_known = true;
  std::string signals = "";          // physical switches, [SIGNALS:] letters
  bool opt_stop = false, single_block = false, block_delete = false, estop_pin = false;
  bool flood = false;
  int32_t feed = 100, rapid_ov = 100, spindle = 100;
  bool deaf = false;                 // ignores every real-time byte
  bool accept_lines = true;
  // Reports
  uint32_t status_cnt = 0u, ov_cnt = 0u;
  bool ov_changed = false;
  int32_t rep_feed = 100, rep_rapid = 100, rep_spindle = 100;
  bool rep_opt = false, rep_sb = false, rep_bd = false, rep_flood = false, rep_estop = false;
  // What the panel did
  std::vector<uint8_t> rt;           // real-time bytes, in order
  std::vector<std::string> lines;
  uint32_t resets = 0u, cycle_starts = 0u;
  bool polling = false;
  // Bytes are executed at the next controller tick, like grblHAL does
  std::vector<uint8_t> pending;

  State GetState() override { return state; }
  bool IsInControl() override { return in_control; }
  uint32_t GetErrorCode() override { return error; }
  bool IsProgramRunning() override { return program_running; }
  bool IsPinActive(char pin) override
  {
    switch(pin)
    {
      case 'T': return rep_opt;
      case 'Q': return rep_sb;
      case 'L': return rep_bd;
      case 'E': return rep_estop;
      default: return false;
    }
  }
  bool AreSignalsKnown() override { return signals_known; }
  bool HasSignal(char s) override { return signals.find(s) != std::string::npos; }
  int32_t GetFeedOverride() override { return rep_feed; }
  int32_t GetRapidOverride() override { return rep_rapid; }
  int32_t GetSpindleOverride() override { return rep_spindle; }
  bool IsCoolantFlood() override { return rep_flood; }
  uint32_t GetStatusCount() override { return status_cnt; }
  uint32_t GetOverrideCount() override { return ov_cnt; }
  void SetPolling(bool on) override { polling = on; }
  void Realtime(uint8_t cmd) override { rt.push_back(cmd); pending.push_back(cmd); }
  void Reset() override { resets++; error = 0u; }
  void CycleStart() override { cycle_starts++; }
  bool SendLine(const char* line) override
  {
    if(!accept_lines) return false;
    lines.push_back(line);
    if(std::strcmp(line, "$B\r") == 0 && signals.find('L') == std::string::npos) block_delete = !block_delete;
    return true;
  }

  static int32_t Clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
  // Execute the queued bytes as grblHAL would
  void Execute(void)
  {
    for(uint8_t c : pending)
    {
      if(deaf) continue;
      int32_t f = feed, s = spindle, r = rapid_ov;
      switch(c)
      {
        case CMD_OPTIONAL_STOP_TOGGLE: if(signals.find('T') == std::string::npos) opt_stop = !opt_stop; break;
        case CMD_SINGLE_BLOCK_TOGGLE:  if(signals.find('Q') == std::string::npos) single_block = !single_block; break;
        case CMD_COOLANT_FLOOD_TOGGLE:
          if(state == ST_IDLE || state == ST_RUN || state == ST_HOLD) flood = !flood;
          break;
        case CMD_FEED_COARSE_PLUS:  feed = Clamp(feed + 10, 10, 200); break;
        case CMD_FEED_COARSE_MINUS: feed = Clamp(feed - 10, 10, 200); break;
        case CMD_FEED_FINE_PLUS:    feed = Clamp(feed + 1, 10, 200); break;
        case CMD_FEED_FINE_MINUS:   feed = Clamp(feed - 1, 10, 200); break;
        case CMD_SPINDLE_COARSE_PLUS:  spindle = Clamp(spindle + 10, 10, 200); break;
        case CMD_SPINDLE_COARSE_MINUS: spindle = Clamp(spindle - 10, 10, 200); break;
        case CMD_SPINDLE_FINE_PLUS:    spindle = Clamp(spindle + 1, 10, 200); break;
        case CMD_SPINDLE_FINE_MINUS:   spindle = Clamp(spindle - 1, 10, 200); break;
        case CMD_RAPID_RESET:  rapid_ov = 100; break;
        case CMD_RAPID_MEDIUM: rapid_ov = 50; break;
        case CMD_RAPID_LOW:    rapid_ov = 25; break;
        default: break;
      }
      if(f != feed || s != spindle || r != rapid_ov) ov_changed = true;
    }
    pending.clear();
  }
  // One status report
  void Report(void)
  {
    status_cnt++;
    rep_opt = opt_stop; rep_sb = single_block; rep_bd = block_delete; rep_flood = flood; rep_estop = estop_pin;
    if(ov_changed || (status_cnt % 10u) == 0u)
    {
      ov_cnt++;
      rep_feed = feed; rep_rapid = rapid_ov; rep_spindle = spindle;
      ov_changed = false;
    }
  }
  size_t Count(uint8_t cmd) const
  {
    size_t n = 0u;
    for(uint8_t c : rt) n += (c == cmd);
    return n;
  }
};

// *****************************************************************************
// ***   Panel side   **********************************************************
// *****************************************************************************
struct Bench
{
  Machine m;
  PanelCtrl ctrl;
  PanelLinkCore::Snapshot s = {};
  uint32_t now = 0u;
  Bench()
  {
    ctrl.Init();
    s.up = true;
    s.seen = true;
    s.generation = 1u;
    for(uint32_t i = 0u; i < PANEL_SEL_COUNT; i++) { s.latest.sel[i] = 1u; s.confirmed.sel[i] = 1u; }
    s.latest.sel[PANEL_SEL_FEED] = s.confirmed.sel[PANEL_SEL_FEED] = 10u;       // 100 %
    s.latest.sel[PANEL_SEL_SPINDLE] = s.confirmed.sel[PANEL_SEL_SPINDLE] = 11u; // 100 %
    s.latest.sel[PANEL_SEL_RAPID_STEP] = s.confirmed.sel[PANEL_SEL_RAPID_STEP] = 3u; // 100 %
    m.Report();
    m.ov_cnt = 1u;
  }
  // Both views the same(a confirmed frame)
  void Button(uint32_t b, bool on)
  {
    uint16_t bit = (uint16_t)(1u << b);
    if(on) { s.latest.buttons |= bit; s.confirmed.buttons |= bit; }
    else { s.latest.buttons &= (uint16_t)~bit; s.confirmed.buttons &= (uint16_t)~bit; }
  }
  void Press(uint32_t b) { s.latest.press_cnt[b]++; s.confirmed.press_cnt[b]++; }
  void Sel(uint32_t sel, uint8_t pos) { s.latest.sel[sel] = pos; s.confirmed.sel[sel] = pos; }
  // Run for ms: the panel every 10 ms, the controller executes bytes every
  // 10 ms and reports every 100 ms
  void Run(uint32_t ms)
  {
    for(uint32_t t = 0u; t < ms; t += PanelCtrl::PERIOD_MS)
    {
      ctrl.Run(s, m, now);
      now += PanelCtrl::PERIOD_MS;
      m.Execute();
      if((now % 100u) == 0u) m.Report();
    }
  }
  std::string Msg() const { return ctrl.GetMessage() ? ctrl.GetMessage() : ""; }
};

static void TestLink(void)
{
  Bench b;
  b.s.up = false;
  b.s.seen = false;
  b.Press(PANEL_BTN_RESET);
  b.Run(200u);
  CHECK(b.m.resets == 0u);
  CHECK(!b.m.polling);
  CHECK(b.Msg() == "");
  b.s.seen = true;
  b.Run(10u);
  CHECK(b.Msg() == "Panel link lost");
  b.s.version_mismatch = true;
  b.Run(10u);
  CHECK(b.Msg() == "Panel version mismatch");
  b.s.version_mismatch = false;
  // Comes UP: the press made while down is discarded
  b.s.up = true;
  b.s.generation = 2u;
  b.Run(50u);
  CHECK(b.m.resets == 0u);
  CHECK(b.m.polling);
  CHECK(b.m.rt.empty());
  b.Press(PANEL_BTN_RESET);
  b.Run(10u);
  CHECK(b.m.resets == 1u);
  b.Run(100u);
  CHECK(b.m.resets == 1u);
  // Link lost again: nothing is sent, polling stops
  b.s.up = false;
  b.Press(PANEL_BTN_FEED_HOLD);
  b.Run(100u);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_HOLD) == 0u);
  CHECK(!b.m.polling);
  Section("link gate and baselines");
}

static void TestStopAndStart(void)
{
  Bench b;
  b.Run(20u);
  // Feed Hold acts on the newest frame, before confirmation
  b.s.latest.press_cnt[PANEL_BTN_FEED_HOLD]++;
  b.Run(10u);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_HOLD) == 1u);
  b.s.confirmed.press_cnt[PANEL_BTN_FEED_HOLD]++;
  b.Run(50u);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_HOLD) == 1u);
  // Reset works in alarm, E-stop and without control
  b.m.state = IPanelMachine::ST_ALARM;
  b.m.in_control = false;
  b.Button(PANEL_BTN_ESTOP, true);
  b.s.latest.press_cnt[PANEL_BTN_RESET] += 2u; // two presses in one frame count once
  b.Run(10u);
  CHECK(b.m.resets == 1u);
  // Cycle Start needs the confirmed view
  b.m.state = IPanelMachine::ST_HOLD;
  b.Button(PANEL_BTN_ESTOP, false);
  b.m.in_control = true;
  b.s.latest.press_cnt[PANEL_BTN_CYCLE_START]++;
  b.Run(30u);
  CHECK(b.m.cycle_starts == 0u);
  b.s.confirmed.press_cnt[PANEL_BTN_CYCLE_START]++;
  b.Run(10u);
  CHECK(b.m.cycle_starts == 1u);
  b.Run(50u);
  CHECK(b.m.cycle_starts == 1u);
  // Refused while stopped or the state doesn't allow it - and not later
  struct { IPanelMachine::State st; bool estop; bool fault; bool pin_e; } refused[] = {
    {IPanelMachine::ST_ALARM, false, false, false}, {IPanelMachine::ST_UNKNOWN, false, false, false},
    {IPanelMachine::ST_JOG, false, false, false}, {IPanelMachine::ST_HOME, false, false, false},
    {IPanelMachine::ST_IDLE, true, false, false}, {IPanelMachine::ST_IDLE, false, true, false},
    {IPanelMachine::ST_IDLE, false, false, true}};
  for(auto& r : refused)
  {
    b.m.state = r.st;
    b.Button(PANEL_BTN_ESTOP, r.estop);
    b.s.latest.flags = r.fault ? PANEL_FLAG_INPUT_FAULT : 0u;
    b.m.estop_pin = r.pin_e;
    b.m.Report();
    b.Press(PANEL_BTN_CYCLE_START);
    b.Run(10u);
    CHECK(b.m.cycle_starts == 1u);
  }
  b.Button(PANEL_BTN_ESTOP, false);
  b.s.latest.flags = 0u;
  b.m.estop_pin = false;
  b.m.Report();
  b.m.state = IPanelMachine::ST_IDLE;
  b.Run(50u);
  CHECK(b.m.cycle_starts == 1u);
  // Allowed states
  IPanelMachine::State ok[] = {IPanelMachine::ST_IDLE, IPanelMachine::ST_RUN, IPanelMachine::ST_HOLD,
                               IPanelMachine::ST_TOOL, IPanelMachine::ST_DOOR};
  for(auto st : ok)
  {
    b.m.state = st;
    b.Press(PANEL_BTN_CYCLE_START);
    b.Run(10u);
  }
  CHECK(b.m.cycle_starts == 6u);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_HOLD) == 1u); // Cycle Start never holds
  Section("Reset, Feed Hold, Cycle Start");
}

static void TestToggles(void)
{
  Bench b;
  b.Run(200u);
  CHECK(b.m.rt.empty());
  // Optional Stop on: one byte, then the report shows it
  b.Button(PANEL_BTN_OPT_STOP, true);
  b.Run(500u);
  CHECK(b.m.Count(IPanelMachine::CMD_OPTIONAL_STOP_TOGGLE) == 1u);
  CHECK(b.m.opt_stop);
  b.Button(PANEL_BTN_OPT_STOP, false);
  b.Run(500u);
  CHECK(b.m.Count(IPanelMachine::CMD_OPTIONAL_STOP_TOGGLE) == 2u);
  CHECK(!b.m.opt_stop);
  // Changed elsewhere: the switch is the master
  b.m.opt_stop = true;
  b.Run(500u);
  CHECK(!b.m.opt_stop);
  // Single Block follows the mode selector
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_SINGLE_BLOCK);
  b.Run(500u);
  CHECK(b.m.single_block);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Run(500u);
  CHECK(!b.m.single_block);
  // Invalid mode is Mode Cancel: single block off, message
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_SINGLE_BLOCK);
  b.Run(500u);
  b.Sel(PANEL_SEL_MODE, PANEL_SEL_INVALID);
  b.Run(500u);
  CHECK(!b.m.single_block);
  CHECK(b.Msg() == "Mode selector invalid");
  b.Sel(PANEL_SEL_MODE, 7u); // reserved
  b.Run(20u);
  CHECK(b.Msg() == "Mode selector invalid");
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(20u);
  CHECK(b.Msg() == "");
  // No feedback: SYNC_TRIES bytes, spaced, then a message and silence
  b.m.deaf = true;
  size_t before = b.m.rt.size();
  b.Button(PANEL_BTN_OPT_STOP, true);
  b.Run(250u);
  CHECK(b.m.rt.size() - before == 1u); // the retry waits SYNC_RETRY_MS
  b.Run(3000u);
  CHECK(b.m.rt.size() - before == PanelCtrl::SYNC_TRIES);
  CHECK(b.Msg() == "Opt stop: no feedback");
  // A new target starts again
  b.m.deaf = false;
  b.Button(PANEL_BTN_OPT_STOP, false);
  b.Run(50u);
  CHECK(b.Msg() == "");
  b.Button(PANEL_BTN_OPT_STOP, true);
  b.Run(500u);
  CHECK(b.m.opt_stop);
  // Controller with its own switch: nothing is sent
  Bench c;
  c.m.signals = "TQL";
  c.Button(PANEL_BTN_OPT_STOP, true);
  c.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_SINGLE_BLOCK);
  c.Button(PANEL_BTN_BLOCK_DELETE, true);
  c.Run(1000u);
  CHECK(c.m.rt.empty());
  CHECK(c.m.lines.empty());
  CHECK(c.Msg() == "Opt stop: ctrl switch");
  // Switches not known yet: nothing is sent either
  Bench d;
  d.m.signals_known = false;
  d.Button(PANEL_BTN_OPT_STOP, true);
  d.Run(1000u);
  CHECK(d.m.rt.empty());
  CHECK(d.Msg() == "Switches: take control");
  // Toggles are real-time: they work without control
  Bench e;
  e.m.in_control = false;
  e.Button(PANEL_BTN_OPT_STOP, true);
  e.Run(500u);
  CHECK(e.m.opt_stop);
  // Unknown state: nothing
  Bench f;
  f.m.state = IPanelMachine::ST_UNKNOWN;
  f.Button(PANEL_BTN_OPT_STOP, true);
  f.Run(1000u);
  CHECK(f.m.rt.empty());
  Section("Optional Stop and Single Block");
}

static void TestBlockDelete(void)
{
  Bench b;
  b.Button(PANEL_BTN_BLOCK_DELETE, true);
  b.m.in_control = false;
  b.Run(500u);
  CHECK(b.m.lines.empty());
  CHECK(b.Msg() == "Blk del: take control");
  b.m.in_control = true;
  b.m.state = IPanelMachine::ST_RUN;
  b.Run(500u);
  CHECK(b.m.lines.empty());
  b.m.state = IPanelMachine::ST_IDLE;
  b.m.program_running = true;
  b.Run(500u);
  CHECK(b.m.lines.empty());
  b.m.program_running = false;
  b.m.error = 15u;
  b.Run(100u);
  CHECK(b.m.lines.empty());
  CHECK(b.Msg() == "Error 15: press Reset");
  b.m.error = 0u;
  b.m.accept_lines = false; // queue full: retried, the try doesn't count
  b.Run(2000u);
  CHECK(b.Msg() != "Blk del: no feedback");
  b.m.accept_lines = true;
  b.Run(500u);
  CHECK(b.m.lines.size() == 1u);
  CHECK(b.m.lines[0] == "$B\r");
  CHECK(b.m.block_delete);
  b.Run(1000u);
  CHECK(b.m.lines.size() == 1u);
  Section("Block Delete");
}

static void TestCoolant(void)
{
  Bench b;
  // A level found at link UP is no change
  b.Button(PANEL_BTN_COOLANT, true);
  b.s.generation = 2u;
  b.Run(500u);
  CHECK(!b.m.flood);
  CHECK(b.m.rt.empty());
  // Off and on again: coolant on
  b.Button(PANEL_BTN_COOLANT, false);
  b.Run(50u);
  b.Button(PANEL_BTN_COOLANT, true);
  b.Run(500u);
  CHECK(b.m.flood);
  CHECK(b.m.Count(IPanelMachine::CMD_COOLANT_FLOOD_TOGGLE) == 1u);
  // The controller switches it off(reset, M9): the panel doesn't fight it
  b.m.flood = false;
  b.Run(1000u);
  CHECK(!b.m.flood);
  // A program's M8 with the switch off stays on
  b.Button(PANEL_BTN_COOLANT, false);
  b.Run(500u);
  b.m.flood = true;
  b.Run(1000u);
  CHECK(b.m.flood);
  // Switch on while already on: nothing to do; off: off
  b.Button(PANEL_BTN_COOLANT, true);
  b.Run(500u);
  b.Button(PANEL_BTN_COOLANT, false);
  b.Run(500u);
  CHECK(!b.m.flood);
  // In JOG the controller ignores the toggle: the change waits
  b.m.state = IPanelMachine::ST_JOG;
  b.Button(PANEL_BTN_COOLANT, true);
  b.Run(1000u);
  CHECK(!b.m.flood);
  size_t sent = b.m.Count(IPanelMachine::CMD_COOLANT_FLOOD_TOGGLE);
  b.m.state = IPanelMachine::ST_IDLE;
  b.Run(500u);
  CHECK(b.m.flood);
  CHECK(b.m.Count(IPanelMachine::CMD_COOLANT_FLOOD_TOGGLE) == sent + 1u);
  // Switching on during E-stop is dropped, not done later
  b.Button(PANEL_BTN_COOLANT, false);
  b.Run(500u);
  b.Button(PANEL_BTN_ESTOP, true);
  b.Button(PANEL_BTN_COOLANT, true);
  b.Run(500u);
  b.Button(PANEL_BTN_ESTOP, false);
  b.Run(1000u);
  CHECK(!b.m.flood);
  // Switching off during E-stop is done
  b.Button(PANEL_BTN_COOLANT, false);
  b.Run(100u);
  b.Button(PANEL_BTN_COOLANT, true);
  b.Run(500u);
  CHECK(b.m.flood);
  b.Button(PANEL_BTN_ESTOP, true);
  b.Button(PANEL_BTN_COOLANT, false);
  b.Run(500u);
  CHECK(!b.m.flood);
  b.Button(PANEL_BTN_ESTOP, false);
  // No feedback
  b.m.deaf = true;
  b.Button(PANEL_BTN_COOLANT, true);
  b.Run(3000u);
  CHECK(b.Msg() == "Coolant: no feedback");
  // after `sent`: on(IDLE), off, on, off in E-stop, then the tries
  CHECK(b.m.Count(IPanelMachine::CMD_COOLANT_FLOOD_TOGGLE) == sent + 4u + PanelCtrl::SYNC_TRIES);
  Section("coolant");
}

static void TestOverrides(void)
{
  Bench b;
  b.Run(500u);
  CHECK(b.m.rt.empty());
  // 100 -> 160 %: coarse steps, one per Ov: report, no overshoot
  b.Sel(PANEL_SEL_FEED, 16u);
  b.Run(3000u);
  CHECK(b.m.feed == 160);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_COARSE_PLUS) == 6u);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_FINE_PLUS) == 0u);
  // Off by a few: fine steps
  b.m.feed = 153;
  b.m.ov_changed = true;
  b.Run(2000u);
  CHECK(b.m.feed == 160);
  CHECK(b.m.Count(IPanelMachine::CMD_FEED_FINE_PLUS) == 7u);
  // Down to 10 %
  b.Sel(PANEL_SEL_FEED, 1u);
  b.Run(4000u);
  CHECK(b.m.feed == 10);
  // Invalid selector keeps the target
  b.Sel(PANEL_SEL_FEED, PANEL_SEL_INVALID);
  b.m.feed = 50;
  b.m.ov_changed = true;
  b.Run(2000u);
  CHECK(b.m.feed == 10);
  // Spindle: position n -> 45 + 5n
  b.Sel(PANEL_SEL_SPINDLE, 16u);
  b.Run(3000u);
  CHECK(b.m.spindle == 125);
  b.Sel(PANEL_SEL_SPINDLE, 1u);
  b.Run(3000u);
  CHECK(b.m.spindle == 50);
  // Rapid: 1, 2, 3 -> 25, 50, 100; 4 leaves it alone
  b.Sel(PANEL_SEL_RAPID_STEP, 1u);
  b.Run(500u);
  CHECK(b.m.rapid_ov == 25);
  b.Sel(PANEL_SEL_RAPID_STEP, 2u);
  b.Run(500u);
  CHECK(b.m.rapid_ov == 50);
  b.Sel(PANEL_SEL_RAPID_STEP, 4u);
  b.m.rapid_ov = 25;
  b.m.ov_changed = true;
  b.Run(1000u);
  CHECK(b.m.rapid_ov == 25);
  b.Sel(PANEL_SEL_RAPID_STEP, 3u);
  b.Run(500u);
  CHECK(b.m.rapid_ov == 100);
  // MPG mode: the selector is the step, rapid isn't touched
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_MPG);
  b.Sel(PANEL_SEL_RAPID_STEP, 1u);
  b.Run(1000u);
  CHECK(b.m.rapid_ov == 100);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(500u);
  CHECK(b.m.rapid_ov == 25);
  // Works without control and in every mode
  b.m.in_control = false;
  b.Sel(PANEL_SEL_FEED, 10u);
  b.Run(3000u);
  CHECK(b.m.feed == 100);
  // No feedback: give up after the timeout, message
  b.m.deaf = true;
  b.Sel(PANEL_SEL_FEED, 12u);
  b.Run(3000u);
  CHECK(b.Msg() == "Override: no feedback");
  size_t sent = b.m.rt.size();
  b.Run(3000u);
  CHECK(b.m.rt.size() == sent);
  // A new target tries again
  b.m.deaf = false;
  b.Sel(PANEL_SEL_FEED, 11u);
  b.Run(2000u);
  CHECK(b.m.feed == 110);
  CHECK(b.Msg() == "");
  // No Ov: value yet: nothing sent
  Bench c;
  c.m.ov_cnt = 0u;
  c.m.status_cnt = 1u; // reports without Ov: for a while
  c.Sel(PANEL_SEL_FEED, 16u);
  c.Run(50u);
  CHECK(c.m.rt.empty());
  Section("overrides");
}

static void TestMessages(void)
{
  Bench b;
  b.s.latest.flags = PANEL_FLAG_WDG_RESET;
  b.Run(10u);
  CHECK(b.Msg() == "Panel restarted (WDG)");
  b.m.error = 9u;
  b.Run(10u);
  CHECK(b.Msg() == "Error 9: press Reset");
  b.Button(PANEL_BTN_ESTOP, true);
  b.Run(10u);
  CHECK(b.Msg() == "E-stop active");
  b.s.latest.flags |= PANEL_FLAG_INPUT_FAULT;
  b.Run(10u);
  CHECK(b.Msg() == "Panel input fault");
  // Every message fits
  const char* all[] = {"Panel version mismatch", "Panel link lost", "Panel input fault", "E-stop active",
                       "Error 4294967295: press Reset", "Mode selector invalid", "Switches: take control",
                       "Opt stop: ctrl switch", "Sgl block: ctrl switch", "Blk del: ctrl switch",
                       "Opt stop: no feedback", "Sgl block: no feedback", "Blk del: no feedback",
                       "Blk del: take control", "Coolant: no feedback", "Override: no feedback",
                       "Panel restarted (WDG)"};
  for(const char* t : all)
  {
    if(std::strncmp(t, "Error", 5) == 0) continue; // cut to the limit, checked below
    CHECK(std::strlen(t) <= PanelCtrl::MSG_LEN);
  }
  b.Button(PANEL_BTN_ESTOP, false);
  b.s.latest.flags = 0u;
  b.m.error = 4294967295u;
  b.Run(10u);
  CHECK(b.Msg().size() <= PanelCtrl::MSG_LEN);
  Section("messages");
}

// Random run: invariants over a long random sequence of panel inputs and
// controller states
static void TestRandom(uint32_t seed)
{
  rng_state = seed;
  Bench b;
  uint32_t expected_starts = 0u, expected_resets = 0u;
  for(uint32_t step = 0u; step < 200000u; step++)
  {
    uint32_t r = Rnd();
    size_t lines_before = b.m.lines.size();
    size_t rt_before = b.m.rt.size();
    uint32_t starts_before = b.m.cycle_starts;
    // Random changes
    switch(r % 16u)
    {
      case 0: b.m.state = (IPanelMachine::State)(Rnd() % 11u); break;
      case 1: b.m.in_control = (Rnd() & 1u) != 0u; break;
      case 2: b.m.error = (Rnd() % 4u == 0u) ? 15u : 0u; break;
      case 3: b.m.program_running = (Rnd() & 1u) != 0u; break;
      case 4: b.Button(Rnd() % PANEL_BTN_COUNT, (Rnd() & 1u) != 0u); break;
      case 5: b.Sel(Rnd() % PANEL_SEL_COUNT, (Rnd() % 8u == 0u) ? PANEL_SEL_INVALID : (uint8_t)(1u + Rnd() % 4u)); break;
      case 6: { uint32_t btn = Rnd() % PANEL_BTN_COUNT; if(btn != PANEL_BTN_RESET) b.s.latest.press_cnt[btn]++; } break;
      case 7: { bool was = b.s.up; b.s.up = (Rnd() % 8u) != 0u; if(b.s.up && !was) b.s.generation++; } break;
      case 8: b.m.deaf = (Rnd() % 4u) == 0u; break;
      case 9: b.m.signals = (Rnd() % 4u == 0u) ? "TQL" : ""; b.m.signals_known = (Rnd() % 8u) != 0u; break;
      default: break;
    }
    // A confirmed press of Cycle Start sometimes
    bool cs = (r % 97u) == 0u;
    if(cs) b.s.confirmed.press_cnt[PANEL_BTN_CYCLE_START]++;
    bool rs = (r % 89u) == 0u;
    if(rs) b.s.latest.press_cnt[PANEL_BTN_RESET]++;
    // Keep the confirmed view behind the latest one, like PanelLinkCore
    if(Rnd() % 3u == 0u)
    {
      for(uint32_t i = 0u; i < PANEL_BTN_COUNT; i++)
        if(i != PANEL_BTN_CYCLE_START) b.s.confirmed.press_cnt[i] = b.s.latest.press_cnt[i];
    }
    PanelLinkCore::Snapshot s = b.s;
    bool up = s.up;
    b.Run(10u);
    bool stopped = ((s.latest.buttons & (1u << PANEL_BTN_ESTOP)) != 0u) || (s.latest.flags & PANEL_FLAG_INPUT_FAULT) ||
                   b.m.rep_estop || b.m.state == IPanelMachine::ST_ALARM;
    // Nothing at all without the link
    if(!up)
    {
      CHECK(b.m.lines.size() == lines_before);
      CHECK(b.m.rt.size() == rt_before);
      CHECK(b.m.cycle_starts == starts_before);
    }
    // A line only in control, in IDLE, no program, path open, and only $B
    if(b.m.lines.size() != lines_before)
    {
      CHECK(b.m.in_control && b.m.state == IPanelMachine::ST_IDLE && !b.m.program_running && b.m.error == 0u);
      CHECK(b.m.lines.back() == "$B\r");
    }
    // Cycle Start only from a confirmed press, never while stopped
    if(b.m.cycle_starts != starts_before)
    {
      CHECK(cs);
      CHECK(!stopped);
      CHECK(b.m.cycle_starts == starts_before + 1u);
      expected_starts++;
    }
    if(rs && up) expected_resets++;
    // Never a byte for a switch the controller has
    for(size_t i = rt_before; i < b.m.rt.size(); i++)
    {
      uint8_t c = b.m.rt[i];
      if(c == IPanelMachine::CMD_OPTIONAL_STOP_TOGGLE) CHECK(b.m.signals_known && !b.m.HasSignal('T'));
      if(c == IPanelMachine::CMD_SINGLE_BLOCK_TOGGLE) CHECK(b.m.signals_known && !b.m.HasSignal('Q'));
    }
  }
  CHECK(b.m.cycle_starts == expected_starts);
  CHECK(b.m.resets <= expected_resets);
  CHECK(b.m.cycle_starts > 10u);
  Section("random run");
}

int main(int argc, char** argv)
{
  uint32_t seed = (argc > 1) ? (uint32_t)std::strtoul(argv[1], nullptr, 0) : 1u;
  if(seed == 0u) seed = 1u;
  TestLink();
  TestStopAndStart();
  TestToggles();
  TestBlockDelete();
  TestCoolant();
  TestOverrides();
  TestMessages();
  TestRandom(seed);
  if(failures != 0)
  {
    std::printf("Panel ctrl: %d checks FAILED\n", failures);
    return 1;
  }
  std::printf("Panel ctrl: all tests passed(seed %u)\n", seed);
  return 0;
}
