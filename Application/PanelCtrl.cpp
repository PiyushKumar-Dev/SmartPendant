//******************************************************************************
//  @file PanelCtrl.cpp
//
//  @details Operator panel: what the panel inputs do, source
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelCtrl.h"

#include <cstdio>

// *****************************************************************************
// ***   Public: Init   ********************************************************
// *****************************************************************************
void PanelCtrl::Init(void)
{
  *this = PanelCtrl();
}

// *****************************************************************************
// ***   Public: Run   *********************************************************
// *****************************************************************************
void PanelCtrl::Run(const PanelLinkCore::Snapshot& s, IPanelMachine& m, uint32_t now_ms)
{
  msg[0] = '\0';
  // Fresh status for the closed loops below, also without control(N1)
  m.SetPolling(s.up);

  // Gate 1: link. Nothing is sent without it; presses made meanwhile are
  // discarded by the baseline when it comes back.
  if(!s.up)
  {
    if(s.version_mismatch) SetMsg("Panel version mismatch");
    else if(s.seen) SetMsg("Panel link lost");
    else
    {
      ; // Do nothing - MISRA rule
    }
    return;
  }
  if(s.generation != generation)
  {
    Baseline(s);
  }

  const panel_status_t& latest = s.latest;
  const panel_status_t& conf = s.confirmed;
  IPanelMachine::State st = m.GetState();

  // Gates 3 and 4: stopping actions act on the newest frame, in every state,
  // without control(real-time bytes)
  if(Pressed(latest, seen_latest, PANEL_BTN_RESET)) m.Reset();
  if(Pressed(latest, seen_latest, PANEL_BTN_FEED_HOLD)) m.Realtime(IPanelMachine::CMD_FEED_HOLD);
  // Other counters of the newest frame aren't used: keep them current
  for(uint32_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    seen_latest[i] = latest.press_cnt[i];
  }

  // Gate 2: E-stop(panel or controller), panel input fault, alarm
  bool input_fault = ((latest.flags & PANEL_FLAG_INPUT_FAULT) != 0u);
  bool estop = ((latest.buttons & (1u << PANEL_BTN_ESTOP)) != 0u) || m.IsPinActive('E');
  bool stopped = input_fault || estop || (st == IPanelMachine::ST_ALARM);
  if(input_fault) SetMsg("Panel input fault");
  if(estop) SetMsg("E-stop active");

  // Gate 5: line commands are dropped until Reset(F1)
  uint32_t error = m.GetErrorCode();
  if(error != 0u)
  {
    // Room for any number; SetMsg() cuts to MSG_LEN(grblHAL codes are short)
    char tmp[32u];
    (void)snprintf(tmp, sizeof(tmp), "Error %lu: press Reset", (unsigned long)error);
    SetMsg(tmp);
  }

  // Mode: invalid is Mode Cancel(MODES.md section 3)
  uint8_t mode = panel_sel_check(PANEL_SEL_MODE, conf.sel[PANEL_SEL_MODE]);
  if((mode == PANEL_SEL_INVALID) || (mode > MODE_HOME))
  {
    SetMsg("Mode selector invalid");
    mode = MODE_CANCEL;
  }

  // Cycle Start(section 5.1): confirmed press
  if(Pressed(conf, seen_confirmed, PANEL_BTN_CYCLE_START) && !stopped &&
     ((st == IPanelMachine::ST_IDLE) || (st == IPanelMachine::ST_RUN) || (st == IPanelMachine::ST_HOLD) ||
      (st == IPanelMachine::ST_TOOL) || (st == IPanelMachine::ST_DOOR)))
  {
    m.CycleStart();
  }
  for(uint32_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    seen_confirmed[i] = conf.press_cnt[i];
  }

  // Closed loops need a known controller state(gate 8)
  bool level_coolant = ((conf.buttons & (1u << PANEL_BTN_COOLANT)) != 0u);
  if(st != IPanelMachine::ST_UNKNOWN)
  {
    SetTarget(opt_stop, (conf.buttons & (1u << PANEL_BTN_OPT_STOP)) != 0u);
    SetTarget(block_delete, (conf.buttons & (1u << PANEL_BTN_BLOCK_DELETE)) != 0u);
    SetTarget(single_block, mode == MODE_SINGLE_BLOCK);
    Toggle(opt_stop, m, 'T', IPanelMachine::CMD_OPTIONAL_STOP_TOGGLE, now_ms, "Opt stop");
    Toggle(single_block, m, 'Q', IPanelMachine::CMD_SINGLE_BLOCK_TOGGLE, now_ms, "Sgl block");
    BlockDelete(m, st, now_ms);
    Coolant(m, st, level_coolant, stopped, now_ms);
    Overrides(conf, m, mode, now_ms);
  }
  else
  {
    // Coolant acts on changes: a change while the state is unknown is
    // remembered and acted on when it is known again
    Coolant(m, st, level_coolant, stopped, now_ms);
  }

  if((latest.flags & PANEL_FLAG_WDG_RESET) != 0u) SetMsg("Panel restarted (WDG)");
}

// *****************************************************************************
// ***   Private: Baseline   ***************************************************
// *****************************************************************************
void PanelCtrl::Baseline(const PanelLinkCore::Snapshot& s)
{
  generation = s.generation;
  for(uint32_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    seen_latest[i] = s.latest.press_cnt[i];
    seen_confirmed[i] = s.confirmed.press_cnt[i];
  }
  // Switch levels are targets again from now; coolant acts on changes only,
  // so the level found now is no change
  opt_stop = Sync{};
  block_delete = Sync{};
  single_block = Sync{};
  coolant = Sync{};
  coolant_level = ((s.confirmed.buttons & (1u << PANEL_BTN_COOLANT)) != 0u);
  feed = Override{};
  spindle = Override{};
  rapid = Override{};
}

// *****************************************************************************
// ***   Private: Pressed   ****************************************************
// *****************************************************************************
bool PanelCtrl::Pressed(const panel_status_t& st, uint8_t seen[PANEL_BTN_COUNT], uint32_t btn)
{
  bool pressed = (panel_press_delta(st.press_cnt[btn], seen[btn]) > 0u);
  seen[btn] = st.press_cnt[btn];
  return pressed;
}

// *****************************************************************************
// ***   Private: SetTarget   **************************************************
// *****************************************************************************
void PanelCtrl::SetTarget(Sync& s, bool target)
{
  if((!s.active) || (s.target != target))
  {
    s = Sync{};
    s.active = true;
    s.target = target;
  }
}

// *****************************************************************************
// ***   Private: SyncStep   ***************************************************
// *****************************************************************************
bool PanelCtrl::SyncStep(Sync& s, bool actual, uint32_t now_ms, uint32_t status_cnt)
{
  bool send = false;
  if(actual == s.target)
  {
    s.waiting = false;
    s.failed = false;
    s.tries = 0u;
  }
  else if(!s.failed)
  {
    if(s.waiting && (((uint32_t)(now_ms - s.sent_ms) < SYNC_RETRY_MS) ||
                     ((uint32_t)(status_cnt - s.sent_cnt) < SYNC_REPORTS)))
    {
      ; // Wait for the effect of the last try
    }
    else if(s.tries >= SYNC_TRIES)
    {
      s.waiting = false;
      s.failed = true;
    }
    else
    {
      s.tries++;
      s.waiting = true;
      s.sent_ms = now_ms;
      s.sent_cnt = status_cnt;
      send = true;
    }
  }
  else
  {
    ; // Do nothing - MISRA rule
  }
  return send;
}

// *****************************************************************************
// ***   Private: Toggle   *****************************************************
// *****************************************************************************
void PanelCtrl::Toggle(Sync& s, IPanelMachine& m, char letter, uint8_t cmd, uint32_t now_ms, const char* name)
{
  bool actual = m.IsPinActive(letter);
  char tmp[MSG_LEN + 1u];
  if(actual == s.target)
  {
    (void)SyncStep(s, actual, now_ms, m.GetStatusCount());
  }
  // Without [SIGNALS:] the panel can't know whether the controller has a
  // switch of its own. It then ignores the byte and grblHAL puts it into the
  // line buffer, where it breaks the next line(protocol.c) - so don't send.
  else if(!m.AreSignalsKnown())
  {
    SetMsg("Switches: take control");
  }
  else if(m.HasSignal(letter))
  {
    (void)snprintf(tmp, sizeof(tmp), "%s: ctrl switch", name);
    SetMsg(tmp);
  }
  else
  {
    if(SyncStep(s, actual, now_ms, m.GetStatusCount())) m.Realtime(cmd);
    if(s.failed)
    {
      (void)snprintf(tmp, sizeof(tmp), "%s: no feedback", name);
      SetMsg(tmp);
    }
  }
}

// *****************************************************************************
// ***   Private: BlockDelete   ************************************************
// *****************************************************************************
void PanelCtrl::BlockDelete(IPanelMachine& m, IPanelMachine::State st, uint32_t now_ms)
{
  Sync& s = block_delete;
  bool actual = m.IsPinActive('L');
  if(actual == s.target)
  {
    (void)SyncStep(s, actual, now_ms, m.GetStatusCount());
  }
  else if(!m.AreSignalsKnown())
  {
    SetMsg("Switches: take control");
  }
  else if(m.HasSignal('L'))
  {
    SetMsg("Blk del: ctrl switch");
  }
  // $B is a line: needs control and the open command path. Only in IDLE with
  // no program streaming: a line in between would make Program Sender's
  // tracked command read as failed.
  else if(!m.IsInControl())
  {
    SetMsg("Blk del: take control");
  }
  else if((st == IPanelMachine::ST_IDLE) && (!m.IsProgramRunning()) && (m.GetErrorCode() == 0u))
  {
    if(SyncStep(s, actual, now_ms, m.GetStatusCount()))
    {
      // Not queued: the try doesn't count
      if(!m.SendLine("$B\r"))
      {
        s.waiting = false;
        s.tries--;
      }
    }
    if(s.failed) SetMsg("Blk del: no feedback");
  }
  else
  {
    if(s.failed) SetMsg("Blk del: no feedback");
  }
}

// *****************************************************************************
// ***   Private: Coolant   ****************************************************
// *****************************************************************************
void PanelCtrl::Coolant(IPanelMachine& m, IPanelMachine::State st, bool level, bool stopped, uint32_t now_ms)
{
  // The switch acts on changes only: a level that differs from the coolant
  // isn't corrected. So a program's M8/M9 stays as it is, and coolant that a
  // Reset or an alarm switched off doesn't come back by itself.
  if(level != coolant_level)
  {
    coolant_level = level;
    coolant = Sync{};
    coolant.active = true;
    coolant.target = level;
  }
  if(coolant.active)
  {
    bool actual = m.IsCoolantFlood();
    // Switching on while stopped(E-stop, alarm, input fault) is dropped, not
    // remembered for later
    if(coolant.target && stopped)
    {
      coolant.active = false;
    }
    // grblHAL takes the toggle only in IDLE, RUN and HOLD(protocol.c); in
    // other states the change waits
    else if((st == IPanelMachine::ST_IDLE) || (st == IPanelMachine::ST_RUN) || (st == IPanelMachine::ST_HOLD))
    {
      if(SyncStep(coolant, actual, now_ms, m.GetStatusCount())) m.Realtime(IPanelMachine::CMD_COOLANT_FLOOD_TOGGLE);
      // Reached: stop following
      if((actual == coolant.target) && (!coolant.waiting)) coolant.active = false;
      if(coolant.failed) SetMsg("Coolant: no feedback");
    }
    else
    {
      ; // Do nothing - MISRA rule
    }
  }
}

// *****************************************************************************
// ***   Private: OverrideStep   ***********************************************
// *****************************************************************************
int32_t PanelCtrl::OverrideStep(Override& o, int32_t actual, uint32_t now_ms, uint32_t ov_cnt)
{
  int32_t step = 0;
  if((o.target == 0) || (actual == o.target))
  {
    o.waiting = false;
    o.failed = false;
  }
  else if(!o.failed)
  {
    // One step per new Ov: value: wait until the last step shows, or two
    // more Ov: reports came without it
    if(o.waiting)
    {
      if((actual != o.sent_value) || ((uint32_t)(ov_cnt - o.sent_cnt) >= SYNC_REPORTS))
      {
        o.waiting = false;
      }
      else if((uint32_t)(now_ms - o.sent_ms) >= OVERRIDE_TIMEOUT_MS)
      {
        o.waiting = false;
        o.failed = true;
      }
      else
      {
        ; // Do nothing - MISRA rule
      }
    }
    if((!o.waiting) && (!o.failed))
    {
      int32_t diff = o.target - actual;
      if(diff >= OVERRIDE_COARSE) step = 2;
      else if(diff > 0) step = 1;
      else if(diff <= -OVERRIDE_COARSE) step = -2;
      else step = -1;
      o.waiting = true;
      o.sent_value = actual;
      o.sent_ms = now_ms;
      o.sent_cnt = ov_cnt;
    }
  }
  else
  {
    ; // Do nothing - MISRA rule
  }
  return step;
}

// *****************************************************************************
// ***   Private: Overrides   **************************************************
// *****************************************************************************
void PanelCtrl::Overrides(const panel_status_t& c, IPanelMachine& m, uint8_t mode, uint32_t now_ms)
{
  uint32_t ov_cnt = m.GetOverrideCount();
  // No Ov: value yet: nothing to compare with
  if(ov_cnt == 0u) return;

  // Targets from valid positions; an invalid selector keeps the last one
  uint8_t p = panel_sel_check(PANEL_SEL_FEED, c.sel[PANEL_SEL_FEED]);
  if(p != PANEL_SEL_INVALID)
  {
    int32_t t = 10 * (int32_t)p; // 10-160 %
    if(t != feed.target) feed = Override{t, false, false, 0, 0u, 0u};
  }
  p = panel_sel_check(PANEL_SEL_SPINDLE, c.sel[PANEL_SEL_SPINDLE]);
  if(p != PANEL_SEL_INVALID)
  {
    int32_t t = 45 + 5 * (int32_t)p; // 50-125 %
    if(t != spindle.target) spindle = Override{t, false, false, 0, 0u, 0u};
  }
  // Rapid: not in MPG mode, where this selector is the step. Position 4 and
  // MPG mode: the panel doesn't set the rapid override.
  p = panel_sel_check(PANEL_SEL_RAPID_STEP, c.sel[PANEL_SEL_RAPID_STEP]);
  if(mode == MODE_MPG)
  {
    rapid = Override{};
  }
  else if(p != PANEL_SEL_INVALID)
  {
    static const int32_t rapid_pct[4u] = {25, 50, 100, 0};
    int32_t t = rapid_pct[(p - 1u) & 3u];
    if(t != rapid.target) rapid = Override{t, false, false, 0, 0u, 0u};
  }
  else
  {
    ; // Do nothing - MISRA rule
  }

  static const uint8_t feed_cmd[5u] = {IPanelMachine::CMD_FEED_COARSE_MINUS, IPanelMachine::CMD_FEED_FINE_MINUS, 0u,
                                       IPanelMachine::CMD_FEED_FINE_PLUS, IPanelMachine::CMD_FEED_COARSE_PLUS};
  static const uint8_t spindle_cmd[5u] = {IPanelMachine::CMD_SPINDLE_COARSE_MINUS, IPanelMachine::CMD_SPINDLE_FINE_MINUS, 0u,
                                          IPanelMachine::CMD_SPINDLE_FINE_PLUS, IPanelMachine::CMD_SPINDLE_COARSE_PLUS};
  int32_t step = OverrideStep(feed, m.GetFeedOverride(), now_ms, ov_cnt);
  if(step != 0) m.Realtime(feed_cmd[step + 2]);
  step = OverrideStep(spindle, m.GetSpindleOverride(), now_ms, ov_cnt);
  if(step != 0) m.Realtime(spindle_cmd[step + 2]);
  // Rapid has three values, each with its own command
  if(OverrideStep(rapid, m.GetRapidOverride(), now_ms, ov_cnt) != 0)
  {
    m.Realtime((rapid.target == 25) ? IPanelMachine::CMD_RAPID_LOW :
               (rapid.target == 50) ? IPanelMachine::CMD_RAPID_MEDIUM : IPanelMachine::CMD_RAPID_RESET);
  }
  if(feed.failed || spindle.failed || rapid.failed) SetMsg("Override: no feedback");
}

// *****************************************************************************
// ***   Private: SetMsg   *****************************************************
// *****************************************************************************
void PanelCtrl::SetMsg(const char* text)
{
  if(msg[0] == '\0')
  {
    (void)snprintf(msg, sizeof(msg), "%s", text);
  }
}
