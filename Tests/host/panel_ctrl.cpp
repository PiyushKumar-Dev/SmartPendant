// Host test of Application/PanelCtrl.cpp(docs/MODES.md: M5 non-motion part,
// M6 Jog, MPG, ZRN, Home and aux outputs) against a simulated grblHAL
// controller. The controller takes
// the real-time bytes the way grblHAL does(protocol.c): toggles flip flags
// shown in Pn:, overrides step and clamp, coolant toggles only in IDLE, RUN
// and HOLD, and a byte for a switch the controller has itself is not taken.
// A status report every 100 ms, Ov: on a change and every 10th report.
// Motion: a planner that moves at the commanded feed, jog cancel, line
// answers one at a time, homing, aux outputs on their ports(see Machine).
// Checks the gates, frame trust, presses, every closed loop including the
// give-up paths, motion and its cancel paths, the messages, and a random run
// against invariants.
// Argument: random seed(default 1).
#include <cmath>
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
// Lines are answered at the next controller tick, in order, the way GrblComm
// reports them: a closed command path(error) drops them, $J goes into a
// planner that moves at the commanded feed, M64/M65 need IDLE(F17) and an
// existing port, $H homes for HOME_MS and is answered when done. 0x85 empties
// the planner. Rules PanelCtrl must keep are checked when a line is sent:
// breaking one counts a violation.
struct Machine : public IPanelMachine
{
  static constexpr double HOME_MS = 500.0;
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
  bool accept_lines = true;          // GrblComm's queue takes lines
  bool hold_answers = false;         // lines stay unanswered
  bool refuse_jog = false;           // $J answered with an error
  // Axes, homing, spindle, aux
  uint32_t axes = 3u;
  std::string letters = "XYZABC";
  uint32_t max_feed_x100 = 500000u;  // 5000 mm/min
  bool homing_enabled = true, single_axis = true;
  bool homed[6] = {false, false, false, false, false, false};
  bool rep_homed_known = false, rep_homed[6] = {false, false, false, false, false, false};
  bool full_report = false;
  bool spindle_on = false;
  uint32_t rpm = 0u;
  bool rpm_measured = false;          // FS: has the actual speed
  uint32_t gain_calls = 0u;           // GainControl() calls
  bool gain_pending = false;
  int32_t aux_count = 4;
  bool aux_out[8] = {false, false, false, false, false, false, false, false};
  // Motion: planner moves(ms left at their feed), positions in axis units.
  // JOG ends when the panel's moves are done or cancelled; a JOG state set by
  // a test stays.
  struct Move { uint8_t axis; double per_ms; double ms_left; bool zrn; };
  std::vector<Move> planner;
  double pos[6] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
  // Most moves and most time of incremental jogs queued at once
  size_t max_planner = 0u;
  double max_queued_ms = 0.0;
  bool jogging = false;
  bool homing = false;
  double home_ms_left = 0.0;
  uint8_t home_axis = 0u;
  // Lines: sent and not answered yet, last result
  std::vector<std::string> outstanding;
  bool have_line = false;
  LineResult last = LINE_FAILED;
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
  std::vector<std::string> violations;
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
  uint32_t GetAxisCount() override { return axes; }
  char GetAxisLetter(uint8_t axis) override { return (axis < axes) ? letters[axis] : '*'; }
  int32_t GetAxisScaler(uint8_t) override { return 1000; }
  uint32_t GetAxisMaxFeedX100(uint8_t) override { return max_feed_x100; }
  uint32_t FeedToUnitsX100(uint8_t, uint32_t mm) override { return mm * 100u; }
  bool IsHomingEnabled() override { return homing_enabled; }
  bool IsSingleAxisHoming() override { return single_axis; }
  Homed GetHomed(uint8_t axis) override
  {
    if(!rep_homed_known) return HOMED_UNKNOWN;
    return (axis < 6u && rep_homed[axis]) ? HOMED_YES : HOMED_NO;
  }
  bool IsSpindleRunning() override { return spindle_on; }
  uint32_t GetSpindleRpm() override { return rpm; }
  bool IsSpindleRpmMeasured() override { return rpm_measured; }
  // Control is granted with a later status report, not at once
  void GainControl() override { gain_calls++; gain_pending = true; }
  int32_t GetAuxOutputCount() override { return aux_count; }
  void SetPolling(bool on) override { polling = on; }
  void Realtime(uint8_t cmd) override { rt.push_back(cmd); pending.push_back(cmd); }
  void Reset() override
  {
    resets++;
    error = 0u;
    planner.clear();
    homing = false;
    if(state == ST_JOG || state == ST_HOME) state = ST_IDLE;
    // GrblComm abandons the IDs: nothing outstanding is answered OK
    if(!outstanding.empty()) { outstanding.clear(); last = LINE_FAILED; }
  }
  void CycleStart() override { cycle_starts++; }

  void Violation(const std::string& what, const std::string& line) { violations.push_back(what + ": " + line); }
  // GrblComm's checks, then the rules
  bool Queue(const std::string& line, bool jog)
  {
    if(!accept_lines || !in_control || state == ST_UNKNOWN) return false;
    if(jog && state != ST_IDLE && state != ST_JOG) return false;
    if(!outstanding.empty()) Violation("second line in flight", line);
    if(error != 0u) Violation("line with the command path closed", line);
    lines.push_back(line);
    outstanding.push_back(line);
    have_line = true;
    return true;
  }
  bool SendLine(const char* line) override
  {
    std::string l = line;
    if(!Queue(l, false)) return false;
    if(l.compare(0, 2, "$H") == 0 && !(homing_enabled && single_axis && (state == ST_IDLE || state == ST_ALARM)))
      Violation("$H not allowed", l);
    if(l == "$B\r" && signals.find('L') == std::string::npos) block_delete = !block_delete;
    return true;
  }
  bool Jog(uint8_t axis, int32_t distance, uint32_t feed_x100) override
  {
    char t[64];
    std::snprintf(t, sizeof(t), "$J=G91%c%ldF%lu", GetAxisLetter(axis), (long)distance, (unsigned long)feed_x100);
    if(feed_x100 > max_feed_x100) Violation("jog feed above the axis maximum", t);
    return Queue(t, true);
  }
  bool JogToMachineZero(uint8_t axis, uint32_t feed_x100) override
  {
    char t[64];
    std::snprintf(t, sizeof(t), "$J=G53%c0F%lu", GetAxisLetter(axis), (unsigned long)feed_x100);
    if(feed_x100 > max_feed_x100) Violation("ZRN feed above the axis maximum", t);
    return Queue(t, true);
  }
  LineResult GetLineResult() override
  {
    if(!have_line) return LINE_FAILED;
    return outstanding.empty() ? last : LINE_PENDING;
  }

  static int32_t Clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
  void Refuse(uint32_t code) { error = code; last = LINE_FAILED; }
  // One answered line
  bool Answer(const std::string& l)
  {
    if(error != 0u) { last = LINE_FAILED; return true; }
    if(l.compare(0, 3, "$J=") == 0)
    {
      if((state != ST_IDLE && state != ST_JOG) || refuse_jog) { Refuse(8u); return true; }
      char letter = l[6];
      uint8_t axis = (uint8_t)letters.find(letter);
      long dist = 0; unsigned long f = 0u;
      bool zero = (l.compare(3, 3, "G53") == 0);
      std::sscanf(l.c_str() + 7, "%ld F%lu", &dist, &f);
      if(zero) { dist = -std::lround(pos[axis]); std::sscanf(l.c_str() + 7, "0F%lu", &f); }
      else { const char* fp = std::strchr(l.c_str(), 'F'); f = std::strtoul(fp + 1, nullptr, 10); }
      double per_ms = (double)f * 1000.0 / 100.0 / 60000.0; // units per ms(scaler 1000)
      double ms = (per_ms > 0.0) ? std::fabs((double)dist) / per_ms : 0.0;
      planner.push_back(Move{axis, (dist < 0) ? -per_ms : per_ms, ms, zero});
      if(planner.size() > max_planner) max_planner = planner.size();
      double queued = 0.0;
      for(const Move& mv : planner) queued += mv.zrn ? 0.0 : mv.ms_left;
      if(queued > max_queued_ms) max_queued_ms = queued;
      state = ST_JOG;
      jogging = true;
      last = LINE_OK;
      return true;
    }
    if(l.compare(0, 2, "$H") == 0)
    {
      if(!homing_enabled || !single_axis || (state != ST_IDLE && state != ST_ALARM)) { Refuse(5u); return true; }
      homing = true; home_ms_left = HOME_MS; home_axis = (uint8_t)letters.find(l[2]); state = ST_HOME;
      return false; // answered when done
    }
    if(l.compare(0, 4, "M64 ") == 0 || l.compare(0, 4, "M65 ") == 0)
    {
      long port = std::strtol(l.c_str() + 5, nullptr, 10);
      if(state != ST_IDLE) { Refuse(9u); return true; }
      if(port < 0 || port >= aux_count) { Refuse(39u); return true; }
      aux_out[port] = (l[2] == '4');
      last = LINE_OK;
      return true;
    }
    last = LINE_OK;
    return true;
  }
  // Execute the queued bytes as grblHAL would, answer lines, move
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
        case CMD_JOG_CANCEL:
        case CMD_FEED_HOLD:    // a hold ends a jog
          if(state == ST_JOG) { planner.clear(); jogging = false; state = ST_IDLE; }
          break;
        case CMD_STATUS_REPORT_ALL: full_report = true; break;
        default: break;
      }
      if(f != feed || s != spindle || r != rapid_ov) ov_changed = true;
    }
    pending.clear();
    // $H is answered when homing ends
    if(!hold_answers && !homing)
    {
      while(!outstanding.empty())
      {
        if(!Answer(outstanding.front())) break;
        outstanding.erase(outstanding.begin());
      }
    }
    // A state a test set while moving: IDLE is JOG(grblHAL reports JOG while a
    // jog runs), any other state ended the motion(alarm, hold, reset)
    if(!planner.empty() && state != ST_JOG)
    {
      if(state == ST_IDLE) state = ST_JOG;
      else { planner.clear(); jogging = false; }
    }
    // 10 ms of motion
    double t = 10.0;
    while(t > 0.0 && !planner.empty())
    {
      Move& mv = planner.front();
      double d = (mv.ms_left < t) ? mv.ms_left : t;
      pos[mv.axis] += mv.per_ms * d;
      mv.ms_left -= d;
      t -= d;
      if(mv.ms_left <= 1e-9) planner.erase(planner.begin());
    }
    if(planner.empty() && jogging) { jogging = false; if(state == ST_JOG) state = ST_IDLE; }
    if(homing)
    {
      home_ms_left -= 10.0;
      if(home_ms_left <= 0.0)
      {
        homing = false;
        homed[home_axis] = true;
        pos[home_axis] = 0.0;
        state = ST_IDLE;
        full_report = true; // H: is reported after homing
        if(!outstanding.empty()) outstanding.erase(outstanding.begin());
        last = LINE_OK;
      }
    }
  }
  // One status report
  void Report(void)
  {
    if(gain_pending) { gain_pending = false; in_control = true; }
    status_cnt++;
    rep_opt = opt_stop; rep_sb = single_block; rep_bd = block_delete; rep_flood = flood; rep_estop = estop_pin;
    if(ov_changed || (status_cnt % 10u) == 0u)
    {
      ov_cnt++;
      rep_feed = feed; rep_rapid = rapid_ov; rep_spindle = spindle;
      ov_changed = false;
    }
    if(full_report)
    {
      rep_homed_known = true;
      for(int i = 0; i < 6; i++) rep_homed[i] = homed[i];
      full_report = false;
    }
  }
  size_t Count(uint8_t cmd) const
  {
    size_t n = 0u;
    for(uint8_t c : rt) n += (c == cmd);
    return n;
  }
  size_t CountLines(const char* prefix) const
  {
    size_t n = 0u;
    for(const std::string& l : lines) n += (l.compare(0, std::strlen(prefix), prefix) == 0);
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
  // The wheel turned by n counts: a new frame
  void Wheel(int32_t n)
  {
    s.latest.mpg_count = panel_mpg_delta(s.latest.mpg_count, -n);
    s.confirmed.mpg_count = s.latest.mpg_count;
    s.status_frames++;
  }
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
                       "Panel restarted (WDG)", "Axis selector invalid", "Axis not available",
                       "Axis not referenced", "Take control (MPG btn)", "Aux output on: no jog", "Wait: axis moving",
                       "ZRN: only when idle", "Home: only idle/alarm", "Homing disabled ($22)",
                       "1-axis homing off $22", "Lube disabled", "Tool declamp disabled", "Aux port not reported",
                       "Aux port 255 not found", "Lube: only when idle", "Declamp: only idle", "Declamp: Jog mode only",
                       "Declamp: spindle on", "Declamp: wait spindle", "Aux output 255 may be ON",
                       "Aux 255 ON: press Reset"};
  for(const char* t : all)
  {
    if(std::strncmp(t, "Error", 5) == 0) continue; // cut to the limit, checked below
    if(std::strstr(t, "255") != nullptr) continue;  // numbered: port 0-9 fits, checked below
    CHECK(std::strlen(t) <= PanelCtrl::MSG_LEN);
  }
  b.Button(PANEL_BTN_ESTOP, false);
  b.s.latest.flags = 0u;
  b.m.error = 4294967295u;
  b.Run(10u);
  CHECK(b.Msg().size() <= PanelCtrl::MSG_LEN);
  Section("messages");
}

// *****************************************************************************
// ***   M6: motion and aux outputs   ******************************************
// *****************************************************************************
static bool NoViolations(const Bench& b)
{
  for(const std::string& v : b.m.violations) std::printf("  violation: %s\n", v.c_str());
  return b.m.violations.empty();
}

static void TestJog(void)
{
  Bench b;
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Run(50u);
  // Held without a press(held across the change): nothing
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(200u);
  CHECK(b.m.lines.empty());
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(20u);
  // Press and hold: 60 ms segments at the jog feed(1000 mm/min = 1 mm)
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(10u);
  CHECK(b.m.lines.size() == 1u && b.m.lines[0] == "$J=G91X1000F100000");
  b.Run(1000u);
  CHECK(b.m.max_planner <= 2u);
  // About 1 s at 1000 mm/min: 16.7 mm, within one segment
  CHECK(b.m.pos[0] > 15000.0 && b.m.pos[0] < 18700.0);
  CHECK(b.m.state == IPanelMachine::ST_JOG);
  // Release: cancel at once, the axis stops
  b.Button(PANEL_BTN_JOG_PLUS, false);
  size_t cancels = b.m.Count(IPanelMachine::CMD_JOG_CANCEL);
  b.Run(10u);
  CHECK(b.m.Count(IPanelMachine::CMD_JOG_CANCEL) == cancels + 1u);
  CHECK(b.m.planner.empty());
  double stop_pos = b.m.pos[0];
  size_t lines = b.m.lines.size();
  b.Run(300u);
  CHECK(b.m.pos[0] == stop_pos);
  CHECK(b.m.lines.size() == lines);
  // Jog -: negative segments
  b.Press(PANEL_BTN_JOG_MINUS);
  b.Button(PANEL_BTN_JOG_MINUS, true);
  b.Run(300u);
  CHECK(b.m.lines.back() == "$J=G91X-1000F100000");
  CHECK(b.m.pos[0] < stop_pos);
  // The other button too: cancel, and nothing until a new press
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(10u);
  CHECK(b.m.planner.empty());
  b.Button(PANEL_BTN_JOG_PLUS, false);
  lines = b.m.lines.size();
  b.Run(300u);
  CHECK(b.m.lines.size() == lines);
  b.Button(PANEL_BTN_JOG_MINUS, false);
  b.Run(100u);
  // Manual Rapid: the axis maximum times the rapid selector
  b.Button(PANEL_BTN_RAPID, true);
  b.Sel(PANEL_SEL_RAPID_STEP, 1u); // 25 %
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(10u);
  CHECK(b.m.lines.back() == "$J=G91X1250F125000");
  b.Sel(PANEL_SEL_RAPID_STEP, 4u); // no change: keeps 25 %
  b.Run(100u);
  CHECK(b.m.lines.back() == "$J=G91X1250F125000");
  b.Sel(PANEL_SEL_RAPID_STEP, 3u); // 100 %
  b.Run(100u);
  CHECK(b.m.lines.back() == "$J=G91X5000F500000");
  CHECK(b.m.max_planner <= 2u);
  b.Button(PANEL_BTN_RAPID, false);
  b.Run(100u);
  CHECK(b.m.lines.back() == "$J=G91X1000F100000");
  // Mode or axis change: cancel, the held button needs a new press
  b.Sel(PANEL_SEL_AXIS, 2u);
  b.Run(10u);
  CHECK(b.m.planner.empty());
  lines = b.m.lines.size();
  b.Run(300u);
  CHECK(b.m.lines.size() == lines);
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(50u);
  // Y now
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(100u);
  CHECK(b.m.lines.back() == "$J=G91Y1000F100000");
  // Link lost: cancel; back UP: the held button doesn't restart
  b.s.up = false;
  b.Run(10u);
  CHECK(b.m.planner.empty());
  b.s.up = true;
  b.s.generation++;
  lines = b.m.lines.size();
  b.Run(300u);
  CHECK(b.m.lines.size() == lines);
  // E-stop, error, lost control: each cancels
  struct { int what; } stops[] = {{0}, {1}, {2}, {3}};
  for(auto st : stops)
  {
    b.Button(PANEL_BTN_JOG_PLUS, false);
    b.Run(50u);
    b.Press(PANEL_BTN_JOG_PLUS);
    b.Button(PANEL_BTN_JOG_PLUS, true);
    b.Run(100u);
    CHECK(b.m.state == IPanelMachine::ST_JOG);
    if(st.what == 0) b.Button(PANEL_BTN_ESTOP, true);
    if(st.what == 1) b.m.error = 15u;
    if(st.what == 2) b.m.in_control = false;
    if(st.what == 3) b.s.latest.flags = PANEL_FLAG_INPUT_FAULT;
    b.Run(10u);
    CHECK(b.m.planner.empty());
    b.Button(PANEL_BTN_ESTOP, false);
    b.m.error = 0u;
    b.m.in_control = true;
    b.s.latest.flags = 0u;
    lines = b.m.lines.size();
    b.Run(200u);
    CHECK(b.m.lines.size() == lines);
  }
  // A refused segment ends the jog
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(50u);
  b.m.refuse_jog = true;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(200u);
  CHECK(b.m.error == 8u);
  CHECK(b.Msg() == "Error 8: press Reset");
  b.m.refuse_jog = false;
  b.Press(PANEL_BTN_RESET);
  b.Run(50u);
  CHECK(b.m.error == 0u);
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(50u);
  CHECK(NoViolations(b));
  Section("Jog");
}

static void TestJogCancelLost(void)
{
  // 0x85 lost: the axis runs on by two segments at most
  Bench b;
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Run(50u);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(500u);
  b.m.deaf = true;
  double at_release = b.m.pos[0];
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(500u);
  CHECK(b.m.pos[0] - at_release <= 2.0 * 1000.0 + 1.0);
  CHECK(b.m.planner.empty());
  b.m.deaf = false;
  // A segment answered after the cancel: a second cancel follows its "ok"
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(300u);
  b.m.hold_answers = true;
  b.Run(60u);
  size_t cancels = b.m.Count(IPanelMachine::CMD_JOG_CANCEL);
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(10u);
  CHECK(b.m.Count(IPanelMachine::CMD_JOG_CANCEL) == cancels + 1u);
  b.m.hold_answers = false;
  b.Run(20u);
  CHECK(b.m.Count(IPanelMachine::CMD_JOG_CANCEL) == cancels + 2u);
  CHECK(b.m.planner.empty());
  // No answer at all: given up after LINE_TIMEOUT_MS, the jog stops
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(400u);
  CHECK(b.m.state == IPanelMachine::ST_JOG);
  b.m.hold_answers = true;
  size_t lines = b.m.lines.size();
  b.Run(PanelCtrl::LINE_TIMEOUT_MS + 100u);
  CHECK(b.m.lines.size() <= lines + 1u);
  b.m.hold_answers = false;
  b.m.outstanding.clear();
  b.Run(100u);
  lines = b.m.lines.size();
  b.Run(300u);
  CHECK(b.m.lines.size() == lines); // still held, needs a new press
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(50u);
  Section("jog cancel lost or late");
}

static void TestMpg(void)
{
  Bench b;
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_MPG);
  b.Sel(PANEL_SEL_RAPID_STEP, 1u); // 0.001 mm
  b.Run(50u);
  // 4 counts: one detent of 0.001 mm, at the axis maximum
  b.Wheel(4);
  b.Run(10u);
  CHECK(b.m.lines.size() == 1u && b.m.lines[0] == "$J=G91X1F500000");
  // 3 counts: no detent yet; one more makes it
  b.Wheel(3);
  b.Run(50u);
  CHECK(b.m.lines.size() == 1u);
  b.Wheel(1);
  b.Run(50u);
  CHECK(b.m.lines.size() == 2u);
  // Step 1.0 mm, backwards
  b.Sel(PANEL_SEL_RAPID_STEP, 4u);
  b.Run(50u);
  b.Wheel(-8);
  b.Run(100u);
  CHECK(b.m.lines.back() == "$J=G91X-2000F500000");
  CHECK(std::fabs(b.m.pos[0] - (2.0 - 2000.0)) < 0.01);
  // Implausible jump: discarded, no motion, baseline moves on
  uint32_t discarded = b.ctrl.GetMpgDiscarded();
  size_t lines = b.m.lines.size();
  b.Wheel(100000);
  b.Run(100u);
  CHECK(b.ctrl.GetMpgDiscarded() == discarded + 1u);
  CHECK(b.m.lines.size() == lines);
  b.Wheel(4);
  b.Run(100u);
  CHECK(b.m.lines.back() == "$J=G91X1000F500000");
  // Many detents while a move is in flight are sent as one
  b.m.hold_answers = true;
  b.Sel(PANEL_SEL_RAPID_STEP, 2u); // 0.01 mm
  b.Run(10u);
  b.Wheel(4);
  b.Run(10u);
  for(int i = 0; i < 5; i++) { b.Wheel(4); b.Run(10u); }
  b.m.hold_answers = false;
  b.Run(30u);
  CHECK(b.m.lines.back() == "$J=G91X50F500000");
  // Lag limit: a slow axis gets no more than MPG_LAG_MS of travel queued
  b.Run(200u);
  b.m.max_feed_x100 = 60000u; // 600 mm/min: 2 mm in 200 ms
  b.Sel(PANEL_SEL_RAPID_STEP, 4u);
  b.Run(50u);
  double before = b.m.pos[0];
  for(int i = 0; i < 20; i++) { b.Wheel(40); b.Run(10u); } // 10 detents per 10 ms
  b.Run(2000u);
  // Way below the 200 detents turned
  CHECK(b.m.pos[0] - before < 20.0 * 1000.0);
  CHECK(b.m.planner.empty());
  b.m.max_feed_x100 = 500000u;
  // Other modes, invalid step, link loss: counts dropped, not kept
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(50u);
  lines = b.m.lines.size();
  b.Wheel(40);
  b.Run(50u);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_MPG);
  b.Run(200u);
  CHECK(b.m.lines.size() == lines);
  b.Sel(PANEL_SEL_RAPID_STEP, PANEL_SEL_INVALID);
  b.Wheel(40);
  b.Run(50u);
  b.Sel(PANEL_SEL_RAPID_STEP, 4u);
  b.Run(200u);
  CHECK(b.m.lines.size() == lines);
  b.s.up = false;
  b.Run(20u);
  b.s.latest.mpg_count += 40;
  b.s.status_frames++;
  b.s.up = true;
  b.s.generation++;
  b.Run(200u);
  CHECK(b.m.lines.size() == lines);
  // Jog buttons do nothing in MPG mode
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(200u);
  CHECK(b.m.lines.size() == lines);
  b.Button(PANEL_BTN_JOG_PLUS, false);
  // The rapid override isn't touched in MPG mode
  CHECK(b.m.Count(IPanelMachine::CMD_RAPID_RESET) + b.m.Count(IPanelMachine::CMD_RAPID_LOW) +
        b.m.Count(IPanelMachine::CMD_RAPID_MEDIUM) == 0u);
  CHECK(NoViolations(b));
  Section("MPG");
}

// *****************************************************************************
// ***   The panel wheel as the pendant's knob   *******************************
// *****************************************************************************
static void TestKnob(void)
{
  Bench b;
  // JOG mode: whole detents count, nothing moves
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Run(50u);
  int32_t k = b.ctrl.GetKnobCount();
  b.Wheel(8);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k + 2);
  CHECK(b.m.lines.empty());
  // The remainder carries over to the next frame
  b.Wheel(3);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k + 2);
  b.Wheel(1);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k + 3);
  b.Wheel(-12);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k);
  // MPG mode: the wheel jogs and the knob doesn't turn
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_MPG);
  b.Sel(PANEL_SEL_RAPID_STEP, 1u);
  b.Run(50u);
  b.Wheel(8);
  b.Run(50u);
  CHECK(b.ctrl.GetKnobCount() == k);
  CHECK(!b.m.lines.empty());
  // A part detent turned in MPG mode isn't counted after the switch
  b.Wheel(2);
  b.Run(20u);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(20u);
  b.Wheel(2);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k);
  // Invalid mode selector: no knob
  b.Sel(PANEL_SEL_MODE, PANEL_SEL_INVALID);
  b.Run(20u);
  b.Wheel(8);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k);
  // Link lost: no knob; a new link with another count doesn't jump
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(20u);
  k = b.ctrl.GetKnobCount();
  b.s.up = false;
  b.Wheel(8);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k);
  b.s.up = true;
  b.s.generation++;
  b.s.latest.mpg_count += 4000;
  b.s.confirmed.mpg_count = b.s.latest.mpg_count;
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k);
  b.Wheel(4);
  b.Run(20u);
  CHECK(b.ctrl.GetKnobCount() == k + 1);
  Section("Knob");
}

// *****************************************************************************
// ***   The wheel passed to a pendant screen   ********************************
// *****************************************************************************
static void TestWheelPass(void)
{
  Bench b;
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_MPG);
  b.Sel(PANEL_SEL_RAPID_STEP, 1u);
  b.Run(50u);
  // No claim: the panel's own MPG
  b.Wheel(8);
  b.Run(100u);
  CHECK(b.m.lines.size() == 1u);
  CHECK(!b.ctrl.IsWheelPassed());
  int32_t w = b.ctrl.GetWheelMotionCount();
  // A screen claims it while the panel's MPG moves: the panel's motion is
  // cancelled and the clicks are passed only after it settled
  b.Wheel(400);
  b.Run(10u);
  size_t lines = b.m.lines.size();
  b.ctrl.SetScreenClaim(true);
  b.Run(10u);
  CHECK(!b.ctrl.IsWheelPassed());
  b.Run(500u);
  CHECK(b.ctrl.IsWheelPassed());
  CHECK(b.ctrl.GetWheelMotionCount() == w);
  // Passed: detents go to the screen, the panel sends nothing
  lines = b.m.lines.size();
  b.Wheel(8);
  b.Run(20u);
  CHECK(b.ctrl.GetWheelMotionCount() == w + 2);
  b.Wheel(3);
  b.Run(20u);
  CHECK(b.ctrl.GetWheelMotionCount() == w + 2);
  b.Wheel(1);
  b.Run(20u);
  CHECK(b.ctrl.GetWheelMotionCount() == w + 3);
  CHECK(b.m.lines.size() == lines);
  CHECK(b.ctrl.GetKnobCount() == 0);
  // Claim dropped: the screen's jog is cancelled, then the panel's MPG again
  size_t cancels = b.m.Count(IPanelMachine::CMD_JOG_CANCEL);
  b.ctrl.SetScreenClaim(false);
  b.Run(10u);
  CHECK(!b.ctrl.IsWheelPassed());
  CHECK(b.m.Count(IPanelMachine::CMD_JOG_CANCEL) == cancels + 1u);
  b.Run(500u);
  b.Wheel(8);
  b.Run(100u);
  CHECK(b.m.lines.size() == lines + 1u);
  CHECK(b.ctrl.GetWheelMotionCount() == w + 3);
  // Mode not MPG: never passed, the wheel is the knob
  b.ctrl.SetScreenClaim(true);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Run(500u);
  int32_t k = b.ctrl.GetKnobCount();
  b.Wheel(8);
  b.Run(20u);
  CHECK(!b.ctrl.IsWheelPassed());
  CHECK(b.ctrl.GetWheelMotionCount() == w + 3);
  CHECK(b.ctrl.GetKnobCount() == k + 2);
  // Invalid mode selector: not passed
  b.Sel(PANEL_SEL_MODE, PANEL_SEL_INVALID);
  b.Run(500u);
  b.Wheel(8);
  b.Run(20u);
  CHECK(!b.ctrl.IsWheelPassed());
  CHECK(b.ctrl.GetWheelMotionCount() == w + 3);
  // Passed again, then the link is lost: cancelled, not passed, no jump after
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_MPG);
  b.Run(500u);
  CHECK(b.ctrl.IsWheelPassed());
  cancels = b.m.Count(IPanelMachine::CMD_JOG_CANCEL);
  b.s.up = false;
  b.Run(10u);
  CHECK(!b.ctrl.IsWheelPassed());
  CHECK(b.m.Count(IPanelMachine::CMD_JOG_CANCEL) == cancels + 1u);
  b.Wheel(8);
  b.Run(20u);
  b.s.up = true;
  b.s.generation++;
  b.s.latest.mpg_count += 4000;
  b.s.confirmed.mpg_count = b.s.latest.mpg_count;
  b.Run(500u);
  CHECK(b.ctrl.IsWheelPassed());
  CHECK(b.ctrl.GetWheelMotionCount() == w + 3);
  // E-stop: not passed, cancelled
  cancels = b.m.Count(IPanelMachine::CMD_JOG_CANCEL);
  b.Button(PANEL_BTN_ESTOP, true);
  b.Run(10u);
  CHECK(!b.ctrl.IsWheelPassed());
  CHECK(b.m.Count(IPanelMachine::CMD_JOG_CANCEL) >= cancels + 1u);
  b.Wheel(8);
  b.Run(20u);
  CHECK(b.ctrl.GetWheelMotionCount() == w + 3);
  b.Button(PANEL_BTN_ESTOP, false);
  Section("Wheel passed to a screen");
}

static void TestZrnHome(void)
{
  Bench b;
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_ZRN);
  b.Run(10u);
  // Homed state unknown: asked for(0x87), at most once a second
  CHECK(b.m.Count(IPanelMachine::CMD_STATUS_REPORT_ALL) == 1u);
  b.m.full_report = false; // the report didn't come
  b.m.Execute();
  b.Run(500u);
  CHECK(b.m.Count(IPanelMachine::CMD_STATUS_REPORT_ALL) == 1u);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.lines.empty());
  CHECK(b.Msg() == "Axis not referenced");
  b.Run(600u);
  CHECK(b.m.rep_homed_known);
  CHECK(b.m.Count(IPanelMachine::CMD_STATUS_REPORT_ALL) == 2u);
  // Known, not homed: refused
  b.Press(PANEL_BTN_JOG_MINUS);
  b.Run(10u);
  CHECK(b.m.lines.empty());
  CHECK(b.Msg() == "Axis not referenced");
  // Home mode: $HX
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_HOME);
  b.Run(50u);
  b.m.homing_enabled = false;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.Msg() == "Homing disabled ($22)");
  b.m.homing_enabled = true;
  b.m.single_axis = false;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.Msg() == "1-axis homing off $22");
  CHECK(b.m.lines.empty());
  b.m.single_axis = true;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.lines.size() == 1u && b.m.lines[0] == "$HX\r");
  CHECK(b.m.state == IPanelMachine::ST_HOME);
  // A press while homing does nothing; homing ends with the answer
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(300u);
  CHECK(b.m.lines.size() == 1u);
  b.Run(400u);
  CHECK(b.m.state == IPanelMachine::ST_IDLE && b.m.homed[0]);
  // From ALARM too, but not with the E-stop
  b.Sel(PANEL_SEL_AXIS, 2u);
  b.m.state = IPanelMachine::ST_ALARM;
  b.Run(50u);
  b.Button(PANEL_BTN_ESTOP, true);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.lines.size() == 1u);
  b.Button(PANEL_BTN_ESTOP, false);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.lines.back() == "$HY\r");
  b.Run(700u);
  // Not in JOG or RUN
  b.m.state = IPanelMachine::ST_RUN;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.Msg() == "Home: only idle/alarm");
  b.m.state = IPanelMachine::ST_IDLE;
  // ZRN of a homed axis: one jog to machine zero, at the ZRN feed
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_ZRN);
  b.Sel(PANEL_SEL_AXIS, 1u);
  b.Run(50u);
  b.m.pos[0] = 30000.0; // 30 mm
  b.Press(PANEL_BTN_JOG_MINUS);
  b.Run(10u);
  CHECK(b.m.lines.back() == "$J=G53X0F100000");
  b.Run(500u);
  // One-shot: keeps going with the button released
  CHECK(b.m.state == IPanelMachine::ST_JOG);
  CHECK(b.m.pos[0] < 30000.0);
  // Another press stops it
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.planner.empty());
  size_t lines = b.m.lines.size();
  b.Run(200u);
  CHECK(b.m.lines.size() == lines);
  // Next press: again, to the end
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(3000u);
  CHECK(std::fabs(b.m.pos[0]) < 1.0);
  // Feed clamped to the axis maximum(F7)
  b.ctrl.Init();
  PanelCtrl::Config cfg;
  cfg.zrn_feed = 9000u;
  b.ctrl.SetConfig(cfg);
  b.s.generation++;
  b.m.pos[0] = 1000.0;
  b.Run(50u);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.lines.back() == "$J=G53X0F500000");
  b.Run(500u);
  // Times the rapid selector: 50 % of 9000 mm/min
  b.Sel(PANEL_SEL_RAPID_STEP, 2u);
  b.Run(20u);
  b.m.pos[0] = 1000.0;
  b.Run(50u);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.m.lines.back() == "$J=G53X0F450000");
  b.Run(3000u);
  b.Sel(PANEL_SEL_RAPID_STEP, 3u);
  b.Run(20u);
  // Not idle: refused
  b.m.state = IPanelMachine::ST_RUN;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(10u);
  CHECK(b.Msg() == "ZRN: only when idle");
  b.m.state = IPanelMachine::ST_IDLE;
  // Mode change stops ZRN
  b.m.pos[0] = 50000.0;
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Run(100u);
  CHECK(b.m.state == IPanelMachine::ST_JOG);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(10u);
  CHECK(b.m.planner.empty());
  CHECK(NoViolations(b));
  Section("ZRN and Home");
}

static void TestAux(void)
{
  Bench b;
  b.m.aux_count = -1;
  b.Run(50u);
  // Port count unknown: refused
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(10u);
  CHECK(b.m.lines.empty());
  CHECK(b.Msg() == "Aux port not reported");
  b.Button(PANEL_BTN_LUBE, false);
  b.m.aux_count = 4;
  b.Run(PanelCtrl::EVENT_MS);
  // Lube: momentary
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(50u);
  CHECK(b.m.lines.size() == 1u && b.m.lines[0] == "M64 P0\r");
  CHECK(b.m.aux_out[0]);
  CHECK(b.Msg() == "");
  b.Run(200u);
  CHECK(b.m.lines.size() == 1u);
  // Jog refused while it may be on
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Run(20u);
  // (mode change dropped the lube press: it goes off)
  CHECK(b.m.lines.back() == "M65 P0\r");
  CHECK(!b.m.aux_out[0]);
  b.Button(PANEL_BTN_LUBE, false);
  b.Run(50u);
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(50u);
  CHECK(b.m.aux_out[0]);
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(10u);
  CHECK(b.Msg() == "Aux output on: no jog");
  CHECK(b.m.CountLines("$J=") == 0u);
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Button(PANEL_BTN_LUBE, false);
  b.Run(50u);
  CHECK(!b.m.aux_out[0]);
  // Not idle: refused; can't switch off until idle(F17)
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(50u);
  CHECK(b.m.aux_out[0]);
  b.m.state = IPanelMachine::ST_ALARM;
  b.Run(50u);
  CHECK(b.m.aux_out[0]);
  CHECK(b.Msg() == "Aux output 0 may be ON");
  b.m.state = IPanelMachine::ST_IDLE;
  b.Run(50u);
  CHECK(!b.m.aux_out[0]);
  CHECK(b.Msg() != "Aux output 0 may be ON");
  b.Button(PANEL_BTN_LUBE, false);
  b.m.state = IPanelMachine::ST_JOG;
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(10u);
  CHECK(b.Msg() == "Lube: only when idle");
  b.m.state = IPanelMachine::ST_IDLE;
  b.Button(PANEL_BTN_LUBE, false);
  b.Run(50u);
  // Error while on: off needs Reset first
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(50u);
  b.m.error = 15u;
  b.Run(50u);
  CHECK(b.Msg() == "Error 15: press Reset");
  b.m.error = 0u;
  b.m.state = IPanelMachine::ST_IDLE;
  // Link lost while on: switched off
  b.Run(20u);
  b.Press(PANEL_BTN_LUBE);
  b.Run(50u);
  CHECK(b.m.aux_out[0]);
  b.s.up = false;
  b.Run(50u);
  CHECK(!b.m.aux_out[0]);
  b.s.up = true;
  b.s.generation++;
  b.Run(200u);
  CHECK(!b.m.aux_out[0]); // still held: needs a new press
  b.Button(PANEL_BTN_LUBE, false);
  b.Run(20u);
  // Tool Declamp: Jog mode, spindle stopped for the spin-down wait
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(20u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(10u);
  CHECK(b.Msg() == "Declamp: Jog mode only");
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.m.spindle_on = true;
  b.Run(20u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(10u);
  CHECK(b.Msg() == "Declamp: spindle on");
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.m.spindle_on = false;
  b.m.rpm = 300u; // still turning
  b.Run(20u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(10u);
  CHECK(b.Msg() == "Declamp: spindle on");
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.m.rpm = 0u;
  b.Run(4000u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(10u);
  CHECK(b.Msg() == "Declamp: wait spindle");
  CHECK(!b.m.aux_out[1]);
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.Run(1000u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(20u);
  CHECK(b.m.lines.back() == "M64 P1\r");
  CHECK(b.m.aux_out[1]);
  // The spindle starts while declamped: clamp at once
  b.m.spindle_on = true;
  b.Run(20u);
  CHECK(b.m.lines.back() == "M65 P1\r");
  CHECK(!b.m.aux_out[1]);
  b.m.spindle_on = false;
  b.Run(6000u);
  CHECK(!b.m.aux_out[1]); // needs a new press
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.Run(20u);
  // Measured speed(spindle feedback in the controller): a measured 0
  // confirms the stop, no spin-down wait; a turning spindle still refuses
  b.m.rpm_measured = true;
  b.m.spindle_on = true;
  b.Run(20u);
  b.m.spindle_on = false;
  b.m.rpm = 120u; // M5 sent, still running down
  b.Run(20u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(10u);
  CHECK(b.Msg() == "Declamp: spindle on");
  CHECK(!b.m.aux_out[1]);
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.m.rpm = 0u;
  b.Run(20u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(20u);
  CHECK(b.m.lines.back() == "M64 P1\r");
  CHECK(b.m.aux_out[1]);
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.Run(20u);
  CHECK(!b.m.aux_out[1]);
  b.m.rpm_measured = false;
  // Disabled port, port beyond the controller's
  b.ctrl.Init();
  PanelCtrl::Config cfg;
  cfg.declamp_port = -1;
  b.ctrl.SetConfig(cfg);
  b.s.generation++;
  b.Run(20u);
  b.Press(PANEL_BTN_TOOL_DECLAMP);
  b.Button(PANEL_BTN_TOOL_DECLAMP, true);
  b.Run(10u);
  CHECK(b.Msg() == "Tool declamp disabled");
  b.Button(PANEL_BTN_TOOL_DECLAMP, false);
  b.m.aux_count = 0;
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(10u);
  CHECK(b.Msg() == "Aux port 0 not found");
  b.Button(PANEL_BTN_LUBE, false);
  b.Run(20u);
  CHECK(b.m.error == 0u);
  // Not in control
  b.m.aux_count = 4;
  b.m.in_control = false;
  b.Press(PANEL_BTN_LUBE);
  b.Button(PANEL_BTN_LUBE, true);
  b.Run(10u);
  CHECK(b.Msg() == "Take control (MPG btn)");
  b.Button(PANEL_BTN_LUBE, false);
  b.m.in_control = true;
  b.Run(20u);
  CHECK(NoViolations(b));
  Section("aux outputs");
}

static void TestAxisSelector(void)
{
  Bench b;
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
  b.Sel(PANEL_SEL_AXIS, PANEL_SEL_INVALID);
  b.Run(20u);
  CHECK(b.Msg() == "Axis selector invalid");
  b.Sel(PANEL_SEL_AXIS, 6u); // reserved
  b.Run(20u);
  CHECK(b.Msg() == "Axis selector invalid");
  b.Sel(PANEL_SEL_AXIS, 4u); // B on a 3 axis machine
  b.Run(20u);
  CHECK(b.Msg() == "Axis not available");
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(100u);
  CHECK(b.m.lines.empty());
  b.Button(PANEL_BTN_JOG_PLUS, false);
  // 5 axes XYZAB: B is index 4
  b.m.axes = 5u;
  b.Run(20u);
  CHECK(b.Msg() == "");
  b.Press(PANEL_BTN_JOG_PLUS);
  b.Button(PANEL_BTN_JOG_PLUS, true);
  b.Run(20u);
  CHECK(!b.m.lines.empty() && b.m.lines.back() == "$J=G91B1000F100000");
  b.Button(PANEL_BTN_JOG_PLUS, false);
  b.Run(20u);
  // Renamed axis: the letter must match
  b.m.letters = "XYZAUC";
  b.Run(20u);
  CHECK(b.Msg() == "Axis not available");
  // Not in control: told in motion modes
  b.m.letters = "XYZABC";
  b.m.in_control = false;
  b.Run(20u);
  CHECK(b.Msg() == "Take control (MPG btn)");
  b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
  b.Run(20u);
  CHECK(b.Msg() == "");
  CHECK(NoViolations(b));
  Section("axis selector");
}

// Settings(M7): clamping, PANEL_ENABLE, PANEL_AUTO_CONTROL, the mode text
static void TestSettings(void)
{
  // Clamped to usable values
  {
    PanelCtrl c;
    c.Init();
    PanelCtrl::Config cfg;
    cfg.jog_feed = 0u;
    cfg.zrn_feed = 0xFFFFFFFFu; // a negative value stored
    cfg.counts_per_detent = 0u;
    cfg.lube_port = -7;
    cfg.declamp_port = 1000;
    cfg.declamp_delay_ms = 0xFFFFFFF0u;
    c.SetConfig(cfg);
    CHECK(c.GetConfig().jog_feed == 1u);
    CHECK(c.GetConfig().zrn_feed == PanelCtrl::MAX_FEED);
    CHECK(c.GetConfig().counts_per_detent == 1u);
    CHECK(c.GetConfig().lube_port == -1);
    CHECK(c.GetConfig().declamp_port == -1);
    CHECK(c.GetConfig().declamp_delay_ms == PanelCtrl::MAX_DECLAMP_DELAY_MS);
    cfg.counts_per_detent = 100u;
    c.SetConfig(cfg);
    CHECK(c.GetConfig().counts_per_detent == PanelCtrl::MAX_COUNTS_PER_DETENT);
    // Init() keeps the settings
    c.Init();
    CHECK(c.GetConfig().counts_per_detent == PanelCtrl::MAX_COUNTS_PER_DETENT);
  }
  // Jog feed from the settings
  {
    Bench b;
    PanelCtrl::Config cfg;
    cfg.jog_feed = 600u;
    b.ctrl.SetConfig(cfg);
    b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
    b.Run(20u);
    b.Press(PANEL_BTN_JOG_PLUS);
    b.Button(PANEL_BTN_JOG_PLUS, true);
    b.Run(20u);
    CHECK(!b.m.lines.empty() && b.m.lines.back() == "$J=G91X600F60000");
    b.Button(PANEL_BTN_JOG_PLUS, false);
    b.Run(200u);
    // Times the rapid selector: 1 -> 25 %, 2 -> 50 %, 4 -> the last valid
    static const struct {uint8_t pos; const char* line;} SEL[] =
    {
      {1u, "$J=G91X150F15000"}, {2u, "$J=G91X300F30000"}, {4u, "$J=G91X300F30000"}, {3u, "$J=G91X600F60000"}
    };
    for(uint32_t i = 0u; i < sizeof(SEL) / sizeof(SEL[0]); i++)
    {
      b.Sel(PANEL_SEL_RAPID_STEP, SEL[i].pos);
      b.Run(20u);
      b.Press(PANEL_BTN_JOG_PLUS);
      b.Button(PANEL_BTN_JOG_PLUS, true);
      b.Run(20u);
      CHECK(!b.m.lines.empty() && b.m.lines.back() == SEL[i].line);
      b.Button(PANEL_BTN_JOG_PLUS, false);
      b.Run(200u);
    }
  }
  // PANEL_ENABLE off: the same as a lost link, without the message; on
  // again, a held button needs a new press
  {
    Bench b;
    b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
    b.Run(20u);
    b.Press(PANEL_BTN_JOG_PLUS);
    b.Button(PANEL_BTN_JOG_PLUS, true);
    b.Run(100u);
    CHECK(b.m.jogging && b.m.polling);
    size_t lines = b.m.lines.size();
    PanelCtrl::Config cfg;
    cfg.enabled = false;
    b.ctrl.SetConfig(cfg);
    b.Run(10u);
    CHECK(!b.m.rt.empty() && b.m.rt.back() == IPanelMachine::CMD_JOG_CANCEL);
    CHECK(!b.m.polling);
    b.Run(500u);
    CHECK(!b.m.jogging);
    CHECK(b.m.lines.size() <= lines + 1u); // at most the segment in flight
    CHECK(b.Msg() == "");
    lines = b.m.lines.size();
    b.Press(PANEL_BTN_FEED_HOLD);
    b.Press(PANEL_BTN_RESET);
    b.Run(50u);
    CHECK(b.m.Count(IPanelMachine::CMD_FEED_HOLD) == 0u && b.m.resets == 0u);
    cfg.enabled = true;
    b.ctrl.SetConfig(cfg);
    b.Run(200u);
    CHECK(b.m.lines.size() == lines); // the held button doesn't start a jog
    CHECK(b.m.Count(IPanelMachine::CMD_FEED_HOLD) == 0u && b.m.resets == 0u); // presses meanwhile discarded
    CHECK(b.m.polling);
    b.Button(PANEL_BTN_JOG_PLUS, false);
    b.Run(20u);
    b.Press(PANEL_BTN_JOG_PLUS);
    b.Button(PANEL_BTN_JOG_PLUS, true);
    b.Run(20u);
    CHECK(b.m.lines.size() > lines && b.m.lines.back() == "$J=G91X1000F100000");
    b.Button(PANEL_BTN_JOG_PLUS, false);
    b.Run(200u);
    // An aux output believed ON goes off when the panel is disabled
    b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
    b.Run(300u);
    b.Press(PANEL_BTN_LUBE);
    b.Button(PANEL_BTN_LUBE, true);
    b.Run(30u);
    CHECK(b.m.aux_out[0]);
    cfg.enabled = false;
    b.ctrl.SetConfig(cfg);
    b.Run(30u);
    CHECK(!b.m.aux_out[0]);
    CHECK(b.m.lines.back() == "M65 P0\r");
    CHECK(NoViolations(b));
  }
  // PANEL_AUTO_CONTROL: once per link UP, mode not Cancel, not in control
  {
    Bench b;
    PanelCtrl::Config cfg;
    cfg.auto_control = true;
    b.ctrl.SetConfig(cfg);
    b.m.in_control = false;
    b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
    b.Run(100u);
    CHECK(b.m.gain_calls == 1u);
    CHECK(b.m.in_control);
    // Released later: not asked again until the link comes UP again
    b.m.in_control = false;
    b.Run(500u);
    CHECK(b.m.gain_calls == 1u);
    b.s.up = false;
    b.Run(50u);
    b.s.up = true;
    b.s.generation++;
    b.Run(50u);
    CHECK(b.m.gain_calls == 2u);
    // Mode Cancel at UP: not asked, also when the mode changes afterwards
    b.m.in_control = false;
    b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_CANCEL);
    b.s.up = false;
    b.Run(50u);
    b.s.up = true;
    b.s.generation++;
    b.Run(50u);
    b.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
    b.Run(100u);
    CHECK(b.m.gain_calls == 2u);
    // Already in control: never asked(the software command is a toggle)
    b.m.in_control = true;
    b.s.up = false;
    b.Run(50u);
    b.s.up = true;
    b.s.generation++;
    b.Run(50u);
    CHECK(b.m.gain_calls == 2u);
    // State unknown at UP: asked when it is known
    b.m.in_control = false;
    b.s.up = false;
    b.Run(50u);
    b.m.state = IPanelMachine::ST_UNKNOWN;
    b.s.up = true;
    b.s.generation++;
    b.Run(50u);
    CHECK(b.m.gain_calls == 2u);
    b.m.state = IPanelMachine::ST_IDLE;
    b.Run(50u);
    CHECK(b.m.gain_calls == 3u);
    // Off(the default): never
    Bench d;
    d.m.in_control = false;
    d.Sel(PANEL_SEL_MODE, PanelCtrl::MODE_JOG);
    d.Run(100u);
    CHECK(d.m.gain_calls == 0u);
  }
  // Mode text for the status box
  {
    panel_status_t c;
    std::memset(&c, 0, sizeof(c));
    char buf[PanelCtrl::MODE_TEXT_LEN + 1u];
    auto text = [&](uint8_t mode, uint8_t axis, uint8_t step) {
      c.sel[PANEL_SEL_MODE] = mode; c.sel[PANEL_SEL_AXIS] = axis; c.sel[PANEL_SEL_RAPID_STEP] = step;
      return std::string(PanelCtrl::ModeText(c, buf, sizeof(buf)));
    };
    CHECK(text(1u, 1u, 1u) == "CANCEL");
    CHECK(text(2u, 1u, 1u) == "SGL BLOCK");
    CHECK(text(3u, 1u, 1u) == "JOG X");
    CHECK(text(4u, 3u, 3u) == "MPG Z x100");
    CHECK(text(4u, 5u, 4u) == "MPG C x1k");
    CHECK(text(4u, 2u, PANEL_SEL_INVALID) == "MPG Y x?");
    CHECK(text(5u, 4u, 1u) == "ZRN B");
    CHECK(text(6u, PANEL_SEL_INVALID, 1u) == "HOME ?");
    CHECK(text(6u, 7u, 1u) == "HOME ?");
    CHECK(text(7u, 1u, 1u) == "MODE ?");
    CHECK(text(PANEL_SEL_INVALID, 1u, 1u) == "MODE ?");
    // Every combination fits
    for(uint32_t md = 0u; md < 256u; md++)
      for(uint32_t ax = 0u; ax < 10u; ax++)
        for(uint32_t st = 0u; st < 6u; st++)
          CHECK(text((uint8_t)md, (uint8_t)ax, (uint8_t)st).size() <= PanelCtrl::MODE_TEXT_LEN);
  }
  Section("settings, enable, auto control, mode text");
}

// Random run: invariants over a long random sequence of panel inputs and
// controller states
static void TestRandom(uint32_t seed)
{
  rng_state = seed;
  Bench b;
  uint32_t expected_starts = 0u, expected_resets = 0u;
  // Cycles in a row in which no panel motion may run, and since when the
  // spindle has been off as PanelCtrl sees it
  uint32_t no_motion_cycles = 0u, quiet_cycles = 0u;
  uint32_t spindle_seen_ms = 0u;
  uint32_t generation = b.s.generation;
  bool was_up = true;
  int failures_before = failures;
  size_t jog_lines = 0u, mpg_lines = 0u, zrn_lines = 0u, home_lines = 0u, aux_lines = 0u;
  size_t passed_steps = 0u;
  static const uint32_t held_btns[4] = {PANEL_BTN_JOG_PLUS, PANEL_BTN_JOG_MINUS, PANEL_BTN_LUBE, PANEL_BTN_TOOL_DECLAMP};
  for(uint32_t step = 0u; step < 200000u; step++)
  {
    uint32_t r = Rnd();
    size_t lines_before = b.m.lines.size();
    size_t rt_before = b.m.rt.size();
    uint32_t starts_before = b.m.cycle_starts;
    // Random changes
    switch(r % 24u)
    {
      // Mostly IDLE and no error: motion needs them
      // grblHAL never reports Idle with motion queued: IDLE isn't forced then
      case 0:
      {
        IPanelMachine::State ns = (Rnd() % 3u == 0u) ? (IPanelMachine::State)(Rnd() % 11u) : IPanelMachine::ST_IDLE;
        if((ns != IPanelMachine::ST_IDLE) || b.m.planner.empty()) b.m.state = ns;
        break;
      }
      case 1: b.m.in_control = (Rnd() % 4u) != 0u; break;
      case 2: b.m.error = (Rnd() % 8u == 0u) ? 15u : 0u; break;
      case 3: b.m.program_running = (Rnd() % 4u) == 0u; break;
      case 4: b.Button(Rnd() % PANEL_BTN_COUNT, (Rnd() & 1u) != 0u); break;
      case 5:
      {
        uint32_t sel = Rnd() % PANEL_SEL_COUNT;
        b.Sel(sel, (uint8_t)((Rnd() % 8u == 0u) ? PANEL_SEL_INVALID : (1u + Rnd() % panel_sel_positions((uint_fast8_t)sel))));
        break;
      }
      case 6: { uint32_t btn = Rnd() % PANEL_BTN_COUNT; if(btn != PANEL_BTN_RESET) b.s.latest.press_cnt[btn]++; } break;
      case 7: { bool was = b.s.up; b.s.up = (Rnd() % 8u) != 0u; if(b.s.up && !was) b.s.generation++; } break;
      case 8: b.m.deaf = (Rnd() % 4u) == 0u; break;
      case 9: b.m.signals = (Rnd() % 4u == 0u) ? "TQL" : ""; b.m.signals_known = (Rnd() % 8u) != 0u; break;
      case 10: case 11: b.Wheel((int32_t)(Rnd() % 41u) - 20); break;
      case 12: case 13: { uint32_t btn = held_btns[Rnd() % 4u]; b.Press(btn); b.Button(btn, true); } break;
      case 14: b.Button(held_btns[Rnd() % 4u], false); break;
      case 15: b.m.spindle_on = (Rnd() % 3u) == 0u; b.m.rpm = (Rnd() % 4u == 0u) ? 500u : 0u; b.m.rpm_measured = (Rnd() % 4u) == 0u; break;
      case 16: b.m.aux_count = (Rnd() % 4u == 0u) ? -1 : (int32_t)(Rnd() % 4u); break;
      case 17:
        b.m.homing_enabled = (Rnd() % 4u) != 0u;
        b.m.single_axis = (Rnd() % 4u) != 0u;
        for(int i = 0; i < 6; i++) b.m.homed[i] = (Rnd() & 1u) != 0u;
        b.m.full_report = true;
        break;
      case 18: b.m.accept_lines = (Rnd() % 8u) != 0u; break;
      case 19: b.m.refuse_jog = (Rnd() % 16u) == 0u; break;
      case 20: b.m.hold_answers = (Rnd() % 16u) == 0u; break;
      // A pendant screen claims the wheel or lets it go
      case 22: b.ctrl.SetScreenClaim((Rnd() % 3u) == 0u); break;
      case 21:
      {
        // Settings changed meanwhile(PANEL_ENABLE, PANEL_AUTO_CONTROL)
        PanelCtrl::Config cfg = b.ctrl.GetConfig();
        cfg.enabled = (Rnd() % 8u) != 0u;
        cfg.auto_control = (Rnd() & 1u) != 0u;
        b.ctrl.SetConfig(cfg);
        break;
      }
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
    // What PanelCtrl sees in this cycle
    PanelLinkCore::Snapshot s = b.s;
    struct
    {
      bool in_control, program_running, spindle_on, rpm_measured, rep_estop, deaf, hold_answers, rep_homed_known;
      IPanelMachine::State state;
      uint32_t error, rpm;
      int32_t aux_count;
      std::string letters;
      bool rep_homed[6];
    } pre = {b.m.in_control, b.m.program_running, b.m.spindle_on, b.m.rpm_measured, b.m.rep_estop, b.m.deaf, b.m.hold_answers,
             b.m.rep_homed_known, b.m.state, b.m.error, b.m.rpm, b.m.aux_count, b.m.letters, {}};
    for(int i = 0; i < 6; i++) pre.rep_homed[i] = b.m.rep_homed[i];
    uint32_t now = b.now;
    // PANEL_ENABLE off is a lost link
    bool up = s.up && b.ctrl.GetConfig().enabled;
    // PanelCtrl baselines(the spin-down wait starts over) when the link comes
    // UP again or the panel is enabled again
    if(up && ((s.generation != generation) || !was_up)) spindle_seen_ms = now;
    if(up) generation = s.generation;
    was_up = up;
    if(pre.spindle_on || (pre.rpm != 0u) || (pre.state == IPanelMachine::ST_UNKNOWN)) spindle_seen_ms = now;
    uint8_t mode = panel_sel_check(PANEL_SEL_MODE, s.confirmed.sel[PANEL_SEL_MODE]);
    if(mode == PANEL_SEL_INVALID || mode > PanelCtrl::MODE_HOME) mode = PanelCtrl::MODE_CANCEL;
    bool estop = ((s.latest.buttons & (1u << PANEL_BTN_ESTOP)) != 0u) || (s.latest.flags & PANEL_FLAG_INPUT_FAULT) ||
                 pre.rep_estop;
    bool stopped = estop || pre.state == IPanelMachine::ST_ALARM;
    bool jog_held = (s.confirmed.buttons & ((1u << PANEL_BTN_JOG_PLUS) | (1u << PANEL_BTN_JOG_MINUS))) != 0u;

    bool was_passed = b.ctrl.IsWheelPassed();
    b.Run(10u);

    // The wheel passed to a screen: only in MPG mode, with the link, not
    // stopped, in control, and the panel sends no MPG move meanwhile. When
    // it stops being passed the screen's jog is cancelled.
    if(b.ctrl.IsWheelPassed())
    {
      passed_steps++;
      CHECK(up && !stopped && pre.in_control && (mode == PanelCtrl::MODE_MPG));
      for(size_t i = lines_before; i < b.m.lines.size(); i++) CHECK(b.m.lines[i].compare(0, 6, "$J=G91") != 0);
    }
    else if(was_passed)
    {
      bool cancelled = false;
      for(size_t i = rt_before; i < b.m.rt.size(); i++) cancelled = cancelled || (b.m.rt[i] == IPanelMachine::CMD_JOG_CANCEL);
      CHECK(cancelled);
    }
    else
    {
      ; // Do nothing - MISRA rule
    }

    // Nothing but jog cancel and switching aux outputs off without the link
    if(!up)
    {
      for(size_t i = lines_before; i < b.m.lines.size(); i++) CHECK(b.m.lines[i].compare(0, 4, "M65 ") == 0);
      for(size_t i = rt_before; i < b.m.rt.size(); i++) CHECK(b.m.rt[i] == IPanelMachine::CMD_JOG_CANCEL);
      CHECK(b.m.cycle_starts == starts_before);
    }
    // Every line in its mode and state
    for(size_t i = lines_before; i < b.m.lines.size(); i++)
    {
      const std::string& l = b.m.lines[i];
      CHECK(pre.in_control);
      if(l.compare(0, 6, "$J=G91") == 0)
      {
        CHECK(up && !stopped && (mode == PanelCtrl::MODE_JOG || mode == PanelCtrl::MODE_MPG));
        if(mode == PanelCtrl::MODE_JOG) jog_lines++; else mpg_lines++;
      }
      else if(l.compare(0, 6, "$J=G53") == 0)
      {
        CHECK(up && !stopped && mode == PanelCtrl::MODE_ZRN && pre.state == IPanelMachine::ST_IDLE);
        uint8_t axis = (uint8_t)pre.letters.find(l[6]);
        CHECK(pre.rep_homed_known && axis < 6u && pre.rep_homed[axis]);
        zrn_lines++;
      }
      else if(l.compare(0, 2, "$H") == 0)
      {
        CHECK(up && !estop && mode == PanelCtrl::MODE_HOME);
        home_lines++;
      }
      else if(l.compare(0, 4, "M64 ") == 0)
      {
        long port = std::strtol(l.c_str() + 5, nullptr, 10);
        CHECK(up && !stopped && pre.state == IPanelMachine::ST_IDLE && !pre.program_running);
        CHECK(port < pre.aux_count);
        if(port == 1)
        {
          CHECK(mode == PanelCtrl::MODE_JOG && !pre.spindle_on && pre.rpm == 0u);
          // Spin-down wait only without a measured speed
          CHECK(pre.rpm_measured || (uint32_t)(now - spindle_seen_ms) >= 5000u);
        }
        aux_lines++;
      }
      else if(l.compare(0, 4, "M65 ") == 0)
      {
        CHECK(pre.state == IPanelMachine::ST_IDLE && !pre.program_running);
      }
      else
      {
        CHECK(l == "$B\r");
        CHECK(pre.state == IPanelMachine::ST_IDLE && !pre.program_running);
      }
    }
    // Panel motion ends within a few cycles once it isn't allowed. A stop
    // made while the controller ignored bytes or answered late takes longer:
    // the cancel is repeated while JOG stays(SYNC_RETRY_MS after two
    // reports), and a late segment is cancelled one cycle after its "ok".
    bool no_motion = !up || stopped || (pre.error != 0u) ||
                     (mode != PanelCtrl::MODE_JOG && mode != PanelCtrl::MODE_MPG && mode != PanelCtrl::MODE_ZRN) ||
                     (mode == PanelCtrl::MODE_JOG && !jog_held) || (!pre.in_control && mode != PanelCtrl::MODE_ZRN);
    no_motion_cycles = no_motion ? (no_motion_cycles + 1u) : 0u;
    quiet_cycles = (b.m.deaf || pre.deaf || b.m.hold_answers || pre.hold_answers) ? 0u : (quiet_cycles + 1u);
    // A cancel lost before the window(a stop the model doesn't see, such as
    // a jog press ending ZRN) is repeated SYNC_RETRY_MS after it: the margin.
    const uint32_t retry_cycles = PanelCtrl::SYNC_RETRY_MS / 10u + 10u;
    if((no_motion_cycles >= 3u) && ((quiet_cycles >= no_motion_cycles + retry_cycles) || (quiet_cycles >= 100u)))
    {
      CHECK(b.m.planner.empty());
    }
    // Queued travel: jog segments keep two(2 * SEG_MS), an MPG move waits
    // for one segment's time and is at most MPG_LAG_MS long(plus a tick)
    CHECK(b.m.max_queued_ms <= (double)(PanelCtrl::SEG_MS + PanelCtrl::MPG_LAG_MS + 10u));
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
    if(failures - failures_before > 20) break;
  }
  CHECK(NoViolations(b));
  CHECK(b.m.cycle_starts == expected_starts);
  CHECK(b.m.resets <= expected_resets);
  CHECK(b.m.cycle_starts > 10u);
  // Every kind of line was exercised
  std::printf("  random run: %zu jog, %zu MPG, %zu ZRN, %zu home, %zu aux lines\n", jog_lines, mpg_lines, zrn_lines,
              home_lines, aux_lines);
  CHECK(jog_lines > 10u && mpg_lines > 10u && zrn_lines > 0u && home_lines > 0u && aux_lines > 0u);
  std::printf("  random run: %zu cycles with the wheel passed to a screen\n", passed_steps);
  CHECK(passed_steps > 10u);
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
  TestJog();
  TestJogCancelLost();
  TestMpg();
  TestKnob();
  TestWheelPass();
  TestZrnHome();
  TestAux();
  TestAxisSelector();
  TestSettings();
  TestRandom(seed);
  if(failures != 0)
  {
    std::printf("Panel ctrl: %d checks FAILED\n", failures);
    return 1;
  }
  std::printf("Panel ctrl: all tests passed(seed %u)\n", seed);
  return 0;
}
