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
#include <cstring>

// *****************************************************************************
// ***   Public: Init   ********************************************************
// *****************************************************************************
void PanelCtrl::Init(void)
{
  Config c = cfg;
  *this = PanelCtrl();
  cfg = c;
}

// *****************************************************************************
// ***   Public: SetConfig   ***************************************************
// *****************************************************************************
void PanelCtrl::SetConfig(const Config& c)
{
  cfg = c;
  // Settings come from EEPROM: anything stored is clamped to a usable range
  if(cfg.jog_feed < 1u) cfg.jog_feed = 1u;
  if(cfg.jog_feed > MAX_FEED) cfg.jog_feed = MAX_FEED;
  if(cfg.zrn_feed < 1u) cfg.zrn_feed = 1u;
  if(cfg.zrn_feed > MAX_FEED) cfg.zrn_feed = MAX_FEED;
  if(cfg.counts_per_detent < 1u) cfg.counts_per_detent = 1u;
  if(cfg.counts_per_detent > MAX_COUNTS_PER_DETENT) cfg.counts_per_detent = MAX_COUNTS_PER_DETENT;
  if((cfg.lube_port < 0) || (cfg.lube_port > MAX_AUX_PORT)) cfg.lube_port = -1;
  if((cfg.declamp_port < 0) || (cfg.declamp_port > MAX_AUX_PORT)) cfg.declamp_port = -1;
  if(cfg.declamp_delay_ms > MAX_DECLAMP_DELAY_MS) cfg.declamp_delay_ms = MAX_DECLAMP_DELAY_MS;
}

// *****************************************************************************
// ***   Public: Run   *********************************************************
// *****************************************************************************
void PanelCtrl::Run(const PanelLinkCore::Snapshot& s, IPanelMachine& m, uint32_t now_ms)
{
  msg[0] = '\0';
  run_ms = now_ms;
  // PANEL_ENABLE off: the link is ignored, the same as LOST
  bool up = s.up && cfg.enabled;
  // Fresh status for the closed loops below, also without control(N1)
  m.SetPolling(up);
  // Answer to the line in flight, also while the link is down
  CheckLine(m, now_ms);
  IPanelMachine::State st = m.GetState();

  // Gate 1: link. Motion stops, aux outputs go off; nothing else is sent.
  // Presses made meanwhile are discarded by the baseline when it comes back.
  if(!up)
  {
    StopMotion(m);
    // A pendant screen moving an axis with the wheel stops too
    if(passing) CancelWheel(m, now_ms);
    passing = false;
    if(!cfg.enabled) rebaseline = true;
    else if(s.version_mismatch) SetMsg("Panel version mismatch");
    else if(s.seen) SetMsg("Panel link lost");
    else
    {
      ; // Do nothing - MISRA rule
    }
    AuxMessage(m);
    AuxOutputs(m, st, nullptr, nullptr, MODE_CANCEL, true, now_ms);
    return;
  }
  if((s.generation != generation) || rebaseline)
  {
    rebaseline = false;
    Baseline(s, now_ms);
  }

  const panel_status_t& latest = s.latest;
  const panel_status_t& conf = s.confirmed;

  // Gates 3 and 4: stopping actions act on the newest frame, in every state,
  // without control(real-time bytes)
  if(Pressed(latest, seen_latest, PANEL_BTN_RESET))
  {
    m.Reset();
    // The reset stops every motion in the controller: forget the local one
    motion = MOTION_NONE;
    cancel_after_ack = false;
    jog_latch[0u] = false;
    jog_latch[1u] = false;
    mpg_counts = 0;
    mpg_pending = 0;
    settling = true;
    settle_cnt = m.GetStatusCount();
  }
  if(Pressed(latest, seen_latest, PANEL_BTN_FEED_HOLD))
  {
    m.Realtime(IPanelMachine::CMD_FEED_HOLD);
    // A hold ends a jog in grblHAL; the panel stops sending too
    StopMotion(m);
  }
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
  if(stopped) StopMotion(m);

  // Gate 5: line commands are dropped until Reset(F1)
  uint32_t error = m.GetErrorCode();
  if(error != 0u)
  {
    // Room for any number; SetMsg() cuts to MSG_LEN(grblHAL codes are short)
    char tmp[32u];
    (void)snprintf(tmp, sizeof(tmp), "Error %lu: press Reset", (unsigned long)error);
    SetMsg(tmp);
    // No more segments can be sent: stop what is queued. Homing can't be
    // cancelled this way(Reset does it).
    if(motion != MOTION_HOME) StopMotion(m);
  }
  AuxMessage(m);

  // Mode: invalid is Mode Cancel(MODES.md section 3)
  uint8_t mode = panel_sel_check(PANEL_SEL_MODE, conf.sel[PANEL_SEL_MODE]);
  bool mode_ok = true;
  if((mode == PANEL_SEL_INVALID) || (mode > MODE_HOME))
  {
    SetMsg("Mode selector invalid");
    mode = MODE_CANCEL;
    mode_ok = false;
  }
  // A mode or axis change(to or from invalid too) stops motion and makes
  // held buttons need a new press
  if((conf.sel[PANEL_SEL_MODE] != prev_mode) || (conf.sel[PANEL_SEL_AXIS] != prev_axis))
  {
    prev_mode = conf.sel[PANEL_SEL_MODE];
    prev_axis = conf.sel[PANEL_SEL_AXIS];
    StopMotion(m);
    for(uint32_t i = 0u; i < AUX_CNT; i++)
    {
      aux[i].latch = false;
    }
  }
  // PANEL_AUTO_CONTROL(AGENT_PROMPT section 7): the link came UP with a mode
  // other than Mode Cancel. Once per UP, only while not in control(the
  // software command toggles) and with a known state; Mode Cancel at UP ends it.
  if(auto_pending && (st != IPanelMachine::ST_UNKNOWN))
  {
    auto_pending = false;
    if((mode != MODE_CANCEL) && (!m.IsInControl())) m.GainControl();
  }
  bool motion_mode = (mode == MODE_JOG) || (mode == MODE_MPG) || (mode == MODE_ZRN) || (mode == MODE_HOME);
  uint8_t axis = 0u;
  bool axis_ok = AxisOf(m, panel_sel_check(PANEL_SEL_AXIS, conf.sel[PANEL_SEL_AXIS]), axis, motion_mode);
  if(motion_mode && (!m.IsInControl())) SetMsg("Take control (MPG btn)");
  if((event[0] != '\0') && ((uint32_t)(now_ms - event_ms) < EVENT_MS)) SetMsg(event);

  // Manual Rapid percentage: rapid selector 1-3, the last valid one is kept.
  // Not in MPG mode, where the selector is the step.
  uint8_t rp = panel_sel_check(PANEL_SEL_RAPID_STEP, conf.sel[PANEL_SEL_RAPID_STEP]);
  if((mode != MODE_MPG) && (rp >= 1u) && (rp <= 3u))
  {
    manual_rapid_pct = (rp == 1u) ? 25u : ((rp == 2u) ? 50u : 100u);
  }

  // Presses in the confirmed view, every counter consumed once
  bool pressed[PANEL_BTN_COUNT];
  for(uint32_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    pressed[i] = Pressed(conf, seen_confirmed, i);
  }
  // Jog buttons: a press arms, a release disarms
  static const uint32_t jog_btn[2u] = {PANEL_BTN_JOG_PLUS, PANEL_BTN_JOG_MINUS};
  for(uint32_t i = 0u; i < 2u; i++)
  {
    if(pressed[jog_btn[i]]) jog_latch[i] = true;
    if((conf.buttons & (1u << jog_btn[i])) == 0u) jog_latch[i] = false;
  }

  // After a stop, new motion waits until the controller is out of JOG
  if(settling && (st != IPanelMachine::ST_JOG) && (st != IPanelMachine::ST_UNKNOWN) &&
     ((uint32_t)(m.GetStatusCount() - settle_cnt) >= SYNC_REPORTS))
  {
    settling = false;
  }
  // Still JOG two reports and SYNC_RETRY_MS after the cancel: it was lost
  // (a plain UART drops a corrupted byte). Sent again, a few times: a lost
  // cancel of a jog costs two segments, of ZRN the way to zero.
  else if(settling && (st == IPanelMachine::ST_JOG) && (cancel_tries < CANCEL_TRIES) &&
          ((uint32_t)(m.GetStatusCount() - settle_cnt) >= SYNC_REPORTS) &&
          ((uint32_t)(now_ms - cancel_ms) >= SYNC_RETRY_MS))
  {
    m.Realtime(IPanelMachine::CMD_JOG_CANCEL);
    cancel_tries++;
    cancel_ms = now_ms;
    settle_cnt = m.GetStatusCount();
  }
  else
  {
    ; // Do nothing - MISRA rule
  }
  // MPG moves and ZRN end by themselves: everything answered, the queue's
  // estimated time over, and the controller out of JOG in two reports after
  if(((motion == MOTION_MPG) || (motion == MOTION_ZRN)) && (line_use == LINE_NONE) && (mpg_pending == 0) &&
     ((int32_t)(now_ms - queue_end_ms) >= 0) && (st != IPanelMachine::ST_JOG) && (st != IPanelMachine::ST_UNKNOWN) &&
     ((uint32_t)(m.GetStatusCount() - done_cnt) >= SYNC_REPORTS))
  {
    motion = MOTION_NONE;
  }

  // Gate 6: motion
  bool can_move = m.IsInControl() && (error == 0u) && (!stopped) && (!AnyAuxOn()) &&
                  ((st == IPanelMachine::ST_IDLE) || (st == IPanelMachine::ST_JOG));
  if(mode == MODE_JOG)
  {
    Jog(m, conf, axis_ok, axis, can_move, now_ms);
  }
  // The wheel is the knob only with a valid mode other than MPG: with an
  // invalid selector it could be MPG, and the knob must never turn with a jog
  Mpg(s, m, mode, axis_ok, axis, can_move, mode_ok && (mode != MODE_MPG), now_ms);
  Reference(m, st, mode, axis_ok, axis, pressed[PANEL_BTN_JOG_PLUS] || pressed[PANEL_BTN_JOG_MINUS],
            input_fault || estop, now_ms);

  // Gate 7: Cycle Start(section 5.1), confirmed press
  if(pressed[PANEL_BTN_CYCLE_START] && !stopped &&
     ((st == IPanelMachine::ST_IDLE) || (st == IPanelMachine::ST_RUN) || (st == IPanelMachine::ST_HOLD) ||
      (st == IPanelMachine::ST_TOOL) || (st == IPanelMachine::ST_DOOR)))
  {
    m.CycleStart();
  }

  // Gate 8: closed loops need a known controller state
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
  AuxOutputs(m, st, &conf, pressed, mode, stopped, now_ms);

  if((latest.flags & PANEL_FLAG_WDG_RESET) != 0u) SetMsg("Panel restarted (WDG)");
}

// *****************************************************************************
// ***   Private: Baseline   ***************************************************
// *****************************************************************************
void PanelCtrl::Baseline(const PanelLinkCore::Snapshot& s, uint32_t now_ms)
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
  // Held buttons need a new press; wheel motion during the outage is dropped
  jog_latch[0u] = false;
  jog_latch[1u] = false;
  for(uint32_t i = 0u; i < AUX_CNT; i++)
  {
    aux[i].latch = false;
  }
  mpg_base = s.latest.mpg_count;
  mpg_frames = s.status_frames;
  mpg_ms = now_ms;
  mpg_counts = 0;
  mpg_pending = 0;
  knob_counts = 0;
  wheel_counts = 0;
  prev_mode = s.confirmed.sel[PANEL_SEL_MODE];
  prev_axis = s.confirmed.sel[PANEL_SEL_AXIS];
  // The spin-down wait starts over: nothing is known about the time before
  spindle_off_ms = now_ms;
  // PANEL_AUTO_CONTROL: once per link UP
  auto_pending = cfg.auto_control;
}

// *****************************************************************************
// ***   Private: CheckLine   **************************************************
// *****************************************************************************
void PanelCtrl::CheckLine(IPanelMachine& m, uint32_t now_ms)
{
  if(line_use == LINE_NONE) return;

  IPanelMachine::LineResult r = m.GetLineResult();
  if(r == IPanelMachine::LINE_PENDING)
  {
    bool late = ((uint32_t)(now_ms - line_ms) >= LINE_TIMEOUT_MS);
    // A motion line is never given up on: it could still reach the
    // controller and move the axis(ZRN all the way to zero). Late, the motion
    // is cancelled, and cancelled again when the line is answered. $H is
    // answered when homing is done, however long it takes.
    if(line_use == LINE_MOTION)
    {
      if(late && (motion != MOTION_HOME)) StopMotion(m);
      return;
    }
    if(!late) return;
    r = IPanelMachine::LINE_FAILED;
  }

  LineUse use = line_use;
  line_use = LINE_NONE;
  if(use == LINE_MOTION)
  {
    done_cnt = m.GetStatusCount();
    // A move starts no earlier than its "ok": the queue estimate grows from
    // here, not from sending - a line that waited in GrblComm's queue would
    // otherwise run later than estimated and the queue would grow
    if(r == IPanelMachine::LINE_OK)
    {
      queue_end_ms = (((int32_t)(queue_end_ms - now_ms) > 0) ? queue_end_ms : now_ms) + line_motion_ms;
    }
    if(motion == MOTION_HOME)
    {
      motion = MOTION_NONE;
    }
    else
    {
      // The line may have reached the controller after the jog cancel
      if(cancel_after_ack) m.Realtime(IPanelMachine::CMD_JOG_CANCEL);
      // A refused or lost segment ends the jog
      if(r != IPanelMachine::LINE_OK) StopMotion(m);
    }
    cancel_after_ack = false;
  }
  else if(use == LINE_AUX)
  {
    Aux& a = aux[line_aux];
    // A failed M64 may still have switched the output on: it stays "may be
    // on", and the press is over. M65 counts only when accepted.
    if(line_aux_on)
    {
      if(r != IPanelMachine::LINE_OK) a.latch = false;
    }
    else if(r == IPanelMachine::LINE_OK)
    {
      a.on = false;
    }
    else
    {
      ; // Do nothing - MISRA rule
    }
  }
  else
  {
    ; // Do nothing - MISRA rule
  }
}

// *****************************************************************************
// ***   Private: StopMotion   *************************************************
// *****************************************************************************
void PanelCtrl::StopMotion(IPanelMachine& m)
{
  if((motion == MOTION_JOG) || (motion == MOTION_MPG) || (motion == MOTION_ZRN))
  {
    m.Realtime(IPanelMachine::CMD_JOG_CANCEL);
    // A segment still on its way may arrive after the cancel
    if(line_use == LINE_MOTION) cancel_after_ack = true;
    settling = true;
    settle_cnt = m.GetStatusCount();
    cancel_ms = run_ms;
    cancel_tries = 0u;
    motion = MOTION_NONE;
  }
  jog_latch[0u] = false;
  jog_latch[1u] = false;
  mpg_counts = 0;
  mpg_pending = 0;
}

// *****************************************************************************
// ***   Private: CancelWheel   ************************************************
// *****************************************************************************
void PanelCtrl::CancelWheel(IPanelMachine& m, uint32_t now_ms)
{
  // The screen's own jog isn't known here: cancel whatever jog runs, and the
  // panel's motion waits until the controller is out of JOG(settling). The
  // cancel is repeated while JOG stays, as after StopMotion().
  m.Realtime(IPanelMachine::CMD_JOG_CANCEL);
  settling = true;
  settle_cnt = m.GetStatusCount();
  cancel_ms = now_ms;
  cancel_tries = 0u;
}

// *****************************************************************************
// ***   Private: AxisOf   *****************************************************
// *****************************************************************************
bool PanelCtrl::AxisOf(IPanelMachine& m, uint8_t pos, uint8_t& axis, bool show)
{
  // Axis selector 1-5: X Y Z B C(MODES.md section 3), grblHAL axis index
  static const uint8_t index[5u] = {0u, 1u, 2u, 4u, 5u};
  static const char letter[5u] = {'X', 'Y', 'Z', 'B', 'C'};
  bool ok = false;
  if((pos < 1u) || (pos > 5u))
  {
    if(show) SetMsg("Axis selector invalid");
  }
  else
  {
    axis = index[pos - 1u];
    if((axis < m.GetAxisCount()) && (m.GetAxisLetter(axis) == letter[pos - 1u]))
    {
      ok = true;
    }
    else if(show)
    {
      SetMsg("Axis not available");
    }
    else
    {
      ; // Do nothing - MISRA rule
    }
  }
  return ok;
}

// *****************************************************************************
// ***   Private: JogFeed   ****************************************************
// *****************************************************************************
uint32_t PanelCtrl::JogFeed(IPanelMachine& m, uint8_t axis, bool manual_rapid)
{
  uint32_t max_feed = m.GetAxisMaxFeedX100(axis);
  // PANEL_JOG_FEED times the rapid selector(owner 2026-12-30: jog speed
  // follows the selector, 100 % = the setting)
  uint32_t f = (uint32_t)(((uint64_t)m.FeedToUnitsX100(axis, cfg.jog_feed) * manual_rapid_pct) / 100u);
  // Manual Rapid: the axis maximum times the rapid selector
  if(manual_rapid && (max_feed != 0u)) f = (uint32_t)(((uint64_t)max_feed * manual_rapid_pct) / 100u);
  if((max_feed != 0u) && (f > max_feed)) f = max_feed;
  if(f == 0u) f = 1u;
  return f;
}

// *****************************************************************************
// ***   Private: SendMotion   *************************************************
// *****************************************************************************
bool PanelCtrl::SendMotion(bool sent, uint32_t now_ms)
{
  if(sent)
  {
    line_use = LINE_MOTION;
    line_ms = now_ms;
  }
  return sent;
}

// *****************************************************************************
// ***   Private: Jog   ********************************************************
// *****************************************************************************
void PanelCtrl::Jog(IPanelMachine& m, const panel_status_t& c, bool axis_ok, uint8_t axis, bool can_move,
                    uint32_t now_ms)
{
  bool plus = ((c.buttons & (1u << PANEL_BTN_JOG_PLUS)) != 0u);
  bool minus = ((c.buttons & (1u << PANEL_BTN_JOG_MINUS)) != 0u);
  // Both or none: no jog
  int32_t dir = (plus && !minus) ? 1 : ((minus && !plus) ? -1 : 0);

  // Running: a release, the other button, or a lost condition cancels
  if((motion == MOTION_JOG) && ((dir != jog_dir) || (!can_move) || (!axis_ok) || (axis != motion_axis)))
  {
    StopMotion(m);
  }
  // Start: a press of the direction held, armed since
  if((motion == MOTION_NONE) && (dir != 0) && jog_latch[(dir > 0) ? 0u : 1u])
  {
    if((!axis_ok) || (!m.IsInControl()))
    {
      // The reason is on the screen already
      jog_latch[(dir > 0) ? 0u : 1u] = false;
    }
    else if(AnyAuxOn())
    {
      SetEvent("Aux output on: no jog", now_ms);
      jog_latch[(dir > 0) ? 0u : 1u] = false;
    }
    else if(!can_move)
    {
      jog_latch[(dir > 0) ? 0u : 1u] = false;
    }
    // The last stop isn't over or a line is in flight: wait, still armed
    else if(settling || (line_use != LINE_NONE))
    {
      ; // Do nothing - MISRA rule
    }
    else
    {
      motion = MOTION_JOG;
      motion_axis = axis;
      jog_dir = dir;
      queue_end_ms = now_ms;
    }
  }
  // Keep at most two segments queued: the next only after the last "ok" and
  // when no more than one segment's time is left
  if((motion == MOTION_JOG) && (line_use == LINE_NONE) && ((int32_t)(queue_end_ms - now_ms) <= (int32_t)SEG_MS))
  {
    uint32_t f = JogFeed(m, axis, (c.buttons & (1u << PANEL_BTN_RAPID)) != 0u);
    int32_t scaler = m.GetAxisScaler(axis);
    if(scaler <= 0) scaler = 1000;
    // feed_x100 / 100 units per minute, scaler counts per unit
    int64_t len = ((int64_t)f * scaler * SEG_MS) / 6000000;
    if(len < 1) len = 1;
    if(SendMotion(m.Jog(axis, (int32_t)len * jog_dir, f), now_ms))
    {
      line_motion_ms = SEG_MS;
    }
  }
}

// *****************************************************************************
// ***   Private: Mpg   ********************************************************
// *****************************************************************************
void PanelCtrl::Mpg(const PanelLinkCore::Snapshot& s, IPanelMachine& m, uint8_t mode, bool axis_ok, uint8_t axis,
                    bool can_move, bool knob, uint32_t now_ms)
{
  int32_t cpd = (int32_t)cfg.counts_per_detent;
  uint8_t step_pos = panel_sel_check(PANEL_SEL_RAPID_STEP, s.confirmed.sel[PANEL_SEL_RAPID_STEP]);
  // A pendant screen that claims the wheel gets it in MPG mode, and the
  // panel's own MPG doesn't run: one wheel, one motion path. The clicks are
  // passed only after the panel's own motion has finished and settled.
  bool pass = (mode == MODE_MPG) && screen_claim && can_move && (motion == MOTION_NONE) && (!settling);
  bool use = (mode == MODE_MPG) && (!screen_claim) && axis_ok && (step_pos != PANEL_SEL_INVALID) && can_move &&
             (((motion == MOTION_NONE) && (!settling)) || ((motion == MOTION_MPG) && (motion_axis == axis)));
  // The screen lost the wheel(claim dropped, mode or state changed): cancel
  // its jog, and the panel's own MPG waits until the controller is out of JOG
  if(passing && (!pass)) CancelWheel(m, now_ms);
  passing = pass;

  // New frames: the wheel difference since the last one used, if plausible.
  // The count of the newest frame is used(PROTOCOL.md 6.3): no frame pair.
  if(s.status_frames != mpg_frames)
  {
    int32_t delta = panel_mpg_delta(s.latest.mpg_count, mpg_base);
    uint32_t dt = now_ms - mpg_ms;
    // Older frames would have made the link LOST
    if(dt > 100u) dt = 100u;
    int64_t limit = ((int64_t)MPG_MAX_COUNTS_PER_S * (int64_t)(dt + MPG_SLACK_MS)) / 1000;
    int64_t mag = (delta < 0) ? -(int64_t)delta : (int64_t)delta;
    if(mag > limit)
    {
      mpg_discarded++;
      delta = 0;
    }
    mpg_base = s.latest.mpg_count;
    mpg_ms = now_ms;
    mpg_frames = s.status_frames;
    if(use) mpg_counts += delta;
    if(knob) knob_counts += delta;
    if(pass) wheel_counts += delta;
  }
  // Knob: whole detents only, the rest waits for the next frame. Counts are
  // dropped while the wheel isn't the knob, so switching from MPG mode doesn't
  // replay the jog on the screen.
  if(knob)
  {
    int32_t det = knob_counts / cpd;
    knob_counts -= det * cpd;
    knob_count = (int32_t)((uint32_t)knob_count + (uint32_t)det);
  }
  else
  {
    knob_counts = 0;
  }
  // The same for the clicks passed to a screen
  if(pass)
  {
    int32_t det = wheel_counts / cpd;
    wheel_counts -= det * cpd;
    wheel_count = (int32_t)((uint32_t)wheel_count + (uint32_t)det);
  }
  else
  {
    wheel_counts = 0;
  }
  // Counts are dropped, not kept, while they can't be used. A move already
  // queued is cancelled(control lost, step selector invalid), like a jog.
  if(!use)
  {
    if(motion == MOTION_MPG) StopMotion(m);
    mpg_counts = 0;
    mpg_pending = 0;
    return;
  }

  int32_t det = mpg_counts / cpd;
  mpg_counts -= det * cpd;
  mpg_pending += det;

  // Step 0.001/0.01/0.1/1 mm(degree), 0.0001-0.1 inch: 1-1000 counts of the
  // axis scaler(1000 or 10000)
  static const int32_t step_units[4u] = {1, 10, 100, 1000};
  int32_t step = step_units[(step_pos - 1u) & 3u];
  uint32_t max_feed = m.GetAxisMaxFeedX100(axis);
  uint32_t f = (max_feed != 0u) ? max_feed : JogFeed(m, axis, false);
  int32_t scaler = m.GetAxisScaler(axis);
  if(scaler <= 0) scaler = 1000;
  // Detents beyond MPG_LAG_MS of travel are dropped
  int64_t lag = ((int64_t)f * scaler * MPG_LAG_MS) / 6000000 / step;
  if(lag < 1) lag = 1;
  if(mpg_pending > lag) mpg_pending = (int32_t)lag;
  if(mpg_pending < -lag) mpg_pending = -(int32_t)lag;

  if((mpg_pending != 0) && (line_use == LINE_NONE) && ((int32_t)(queue_end_ms - now_ms) <= (int32_t)SEG_MS))
  {
    int32_t dist = mpg_pending * step;
    if(SendMotion(m.Jog(axis, dist, f), now_ms))
    {
      // Rounded up: an estimate that ends early would let the queue grow
      int64_t den = (int64_t)f * scaler;
      int64_t ms = ((int64_t)((dist < 0) ? -dist : dist) * 6000000 + den - 1) / den;
      if(ms < 1) ms = 1;
      line_motion_ms = (uint32_t)ms;
      motion = MOTION_MPG;
      motion_axis = axis;
      mpg_pending = 0;
    }
  }
}

// *****************************************************************************
// ***   Private: Reference   **************************************************
// *****************************************************************************
void PanelCtrl::Reference(IPanelMachine& m, IPanelMachine::State st, uint8_t mode, bool axis_ok, uint8_t axis,
                          bool pressed, bool blocked, uint32_t now_ms)
{
  if((mode != MODE_ZRN) && (mode != MODE_HOME)) return;

  // ZRN needs the homed state: H: comes only after homing, at a change and in
  // the full report, so ask for it(a real-time byte, also without control)
  bool ask = (mode == MODE_ZRN) && axis_ok && (st != IPanelMachine::ST_UNKNOWN) &&
             (m.GetHomed(axis) == IPanelMachine::HOMED_UNKNOWN) &&
             ((!homed_req_sent) || ((uint32_t)(now_ms - homed_req_ms) >= HOMED_REQUEST_MS));
  if(ask)
  {
    m.Realtime(IPanelMachine::CMD_STATUS_REPORT_ALL);
    homed_req_ms = now_ms;
    homed_req_sent = true;
  }

  if(!pressed) return;

  // A jog button stops ZRN; homing ignores it(Reset stops homing)
  if(motion == MOTION_ZRN)
  {
    StopMotion(m);
  }
  else if(motion != MOTION_NONE)
  {
    ; // Do nothing - MISRA rule
  }
  // The reason is on the screen already
  else if((!axis_ok) || (!m.IsInControl()) || blocked || (m.GetErrorCode() != 0u))
  {
    ; // Do nothing - MISRA rule
  }
  else if(settling || (line_use != LINE_NONE))
  {
    SetEvent("Wait: axis moving", now_ms);
  }
  else if(AnyAuxOn())
  {
    SetEvent("Aux output on: no jog", now_ms);
  }
  else if(mode == MODE_ZRN)
  {
    if(st != IPanelMachine::ST_IDLE)
    {
      SetEvent("ZRN: only when idle", now_ms);
    }
    else if(m.GetHomed(axis) != IPanelMachine::HOMED_YES)
    {
      SetEvent("Axis not referenced", now_ms);
    }
    else
    {
      uint32_t max_feed = m.GetAxisMaxFeedX100(axis);
      // PANEL_ZRN_FEED times the rapid selector, as the jog
      uint32_t f = (uint32_t)(((uint64_t)m.FeedToUnitsX100(axis, cfg.zrn_feed) * manual_rapid_pct) / 100u);
      // JogInMachineCoodinates() doesn't clamp the feed(F7)
      if((max_feed != 0u) && (f > max_feed)) f = max_feed;
      if(f == 0u) f = 1u;
      if(SendMotion(m.JogToMachineZero(axis, f), now_ms))
      {
        motion = MOTION_ZRN;
        motion_axis = axis;
        // Length unknown here: its end is seen in the state(JOG)
        line_motion_ms = 0u;
      }
    }
  }
  else
  {
    if((st != IPanelMachine::ST_IDLE) && (st != IPanelMachine::ST_ALARM))
    {
      SetEvent("Home: only idle/alarm", now_ms);
    }
    else if(!m.IsHomingEnabled())
    {
      SetEvent("Homing disabled ($22)", now_ms);
    }
    // Never all axes($H) in place of one(MODES.md 4.6)
    else if(!m.IsSingleAxisHoming())
    {
      SetEvent("1-axis homing off $22", now_ms);
    }
    else
    {
      char line[8u];
      (void)snprintf(line, sizeof(line), "$H%c\r", m.GetAxisLetter(axis));
      if(SendMotion(m.SendLine(line), now_ms))
      {
        motion = MOTION_HOME;
        motion_axis = axis;
      }
    }
  }
}

// *****************************************************************************
// ***   Private: AuxRefusal   *************************************************
// *****************************************************************************
const char* PanelCtrl::AuxRefusal(IPanelMachine& m, IPanelMachine::State st, uint32_t i, uint8_t mode, bool stopped,
                                  uint32_t now_ms, char* tmp, uint32_t tmp_size)
{
  const char* refusal = nullptr;
  int32_t port = (i == AUX_LUBE) ? cfg.lube_port : cfg.declamp_port;
  int32_t cnt = m.GetAuxOutputCount();
  if(port < 0)
  {
    refusal = (i == AUX_LUBE) ? "Lube disabled" : "Tool declamp disabled";
  }
  else if(!m.IsInControl())
  {
    refusal = "Take control (MPG btn)";
  }
  // Gates 2 and 5: the reason is on the screen already
  else if(stopped || (m.GetErrorCode() != 0u))
  {
    refusal = "";
  }
  // A wrong port would be refused and close the command path(F1)
  else if(cnt < 0)
  {
    refusal = "Aux port not reported";
  }
  else if(port >= cnt)
  {
    (void)snprintf(tmp, tmp_size, "Aux port %ld not found", (long)port);
    refusal = tmp;
  }
  // grblHAL refuses M64 while jogging(F17); a line inside a program stream
  // would break Program Sender's tracking
  else if((st != IPanelMachine::ST_IDLE) || m.IsProgramRunning() || (motion != MOTION_NONE) || settling)
  {
    refusal = (i == AUX_LUBE) ? "Lube: only when idle" : "Declamp: only idle";
  }
  else if(i == AUX_DECLAMP)
  {
    if(mode != MODE_JOG)
    {
      refusal = "Declamp: Jog mode only";
    }
    else if(m.IsSpindleRunning() || (m.GetSpindleRpm() != 0u))
    {
      refusal = "Declamp: spindle on";
    }
    // Measured speed 0 confirms the stop(owner 2026-12-07). Without a
    // measurement the reported speed is 0 at once after M5 while the
    // spindle still runs down: then the spin-down wait applies.
    else if((!m.IsSpindleRpmMeasured()) && ((uint32_t)(now_ms - spindle_off_ms) < cfg.declamp_delay_ms))
    {
      refusal = "Declamp: wait spindle";
    }
    else
    {
      ; // Do nothing - MISRA rule
    }
  }
  else
  {
    ; // Do nothing - MISRA rule
  }
  return refusal;
}

// *****************************************************************************
// ***   Private: AuxOutputs   *************************************************
// *****************************************************************************
void PanelCtrl::AuxOutputs(IPanelMachine& m, IPanelMachine::State st, const panel_status_t* c, const bool* pressed,
                           uint8_t mode, bool stopped, uint32_t now_ms)
{
  // Spin-down wait: any sign of the spindle, or no knowledge, restarts it
  if(m.IsSpindleRunning() || (m.GetSpindleRpm() != 0u) || (st == IPanelMachine::ST_UNKNOWN))
  {
    spindle_off_ms = now_ms;
  }

  static const uint32_t btn[AUX_CNT] = {PANEL_BTN_LUBE, PANEL_BTN_TOOL_DECLAMP};
  char tmp[MSG_LEN + 1u];
  for(uint32_t i = 0u; i < AUX_CNT; i++)
  {
    Aux& a = aux[i];
    // No frames(link lost): nothing held, everything goes off
    bool held = (c != nullptr) && ((c->buttons & (1u << btn[i])) != 0u);
    const char* refusal = (c != nullptr) ? AuxRefusal(m, st, i, mode, stopped, now_ms, tmp, sizeof(tmp)) : "";
    if((pressed != nullptr) && pressed[btn[i]])
    {
      if(refusal == nullptr) a.latch = true;
      else if(refusal[0] != '\0') SetEvent(refusal, now_ms);
      else
      {
        ; // Do nothing - MISRA rule
      }
    }
    // Momentary: on only while held and allowed; a new press after a drop
    if((!held) || (refusal != nullptr)) a.latch = false;
    a.want = a.latch;
  }

  // One line at a time; switching off waits until grblHAL takes a line
  // without disturbing anything(F17): IDLE, no program, no motion
  bool can_off = m.IsInControl() && (m.GetErrorCode() == 0u) && (st == IPanelMachine::ST_IDLE) &&
                 (!m.IsProgramRunning()) && (motion == MOTION_NONE);
  for(uint32_t i = 0u; (i < AUX_CNT) && (line_use == LINE_NONE); i++)
  {
    Aux& a = aux[i];
    int32_t port = (i == AUX_LUBE) ? cfg.lube_port : cfg.declamp_port;
    char line[24u];
    if(port < 0)
    {
      ; // Do nothing - MISRA rule
    }
    else if(a.want && (!a.on))
    {
      (void)snprintf(line, sizeof(line), "M64 P%ld\r", (long)port);
      if(m.SendLine(line))
      {
        // May be on from now: delivery isn't known until the answer
        a.on = true;
        line_use = LINE_AUX;
        line_aux = (uint8_t)i;
        line_aux_on = true;
        line_ms = now_ms;
      }
    }
    else if((!a.want) && a.on && can_off)
    {
      (void)snprintf(line, sizeof(line), "M65 P%ld\r", (long)port);
      if(m.SendLine(line))
      {
        line_use = LINE_AUX;
        line_aux = (uint8_t)i;
        line_aux_on = false;
        line_ms = now_ms;
      }
    }
    else
    {
      ; // Do nothing - MISRA rule
    }
  }
}

// *****************************************************************************
// ***   Private: AuxMessage   *************************************************
// *****************************************************************************
void PanelCtrl::AuxMessage(IPanelMachine& m)
{
  // grblHAL never switches an aux output off by itself(F19)
  for(uint32_t i = 0u; i < AUX_CNT; i++)
  {
    if(aux[i].on && (!aux[i].want))
    {
      long port = (long)((i == AUX_LUBE) ? cfg.lube_port : cfg.declamp_port);
      char tmp[48u];
      if(m.GetErrorCode() != 0u) (void)snprintf(tmp, sizeof(tmp), "Aux %ld ON: press Reset", port);
      else (void)snprintf(tmp, sizeof(tmp), "Aux output %ld may be ON", port);
      SetMsg(tmp);
      break;
    }
  }
}

// *****************************************************************************
// ***   Private: AnyAuxOn   ***************************************************
// *****************************************************************************
bool PanelCtrl::AnyAuxOn(void) const
{
  bool on = false;
  for(uint32_t i = 0u; i < AUX_CNT; i++)
  {
    on = on || aux[i].on;
  }
  return on;
}

// *****************************************************************************
// ***   Private: SetEvent   ***************************************************
// *****************************************************************************
void PanelCtrl::SetEvent(const char* text, uint32_t now_ms)
{
  // The previous event may be the message of this cycle already: the new
  // one takes its place
  bool shown = (event[0] != '\0') && (strcmp(msg, event) == 0);
  (void)snprintf(event, sizeof(event), "%s", text);
  event_ms = now_ms;
  // Shown from this cycle on, unless something more important is
  if(shown) (void)snprintf(msg, sizeof(msg), "%s", event);
  else SetMsg(event);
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
  // One line at a time(M6), and not while the panel moves an axis
  else if((st == IPanelMachine::ST_IDLE) && (!m.IsProgramRunning()) && (m.GetErrorCode() == 0u) &&
          (line_use == LINE_NONE) && (motion == MOTION_NONE))
  {
    if(SyncStep(s, actual, now_ms, m.GetStatusCount()))
    {
      // Not queued: the try doesn't count
      if(m.SendLine("$B\r"))
      {
        line_use = LINE_OTHER;
        line_ms = now_ms;
      }
      else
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

// *****************************************************************************
// ***   Public: ModeText   ****************************************************
// *****************************************************************************
const char* PanelCtrl::ModeText(const panel_status_t& conf, char* buf, uint32_t size)
{
  // Mode selector positions 1-6(MODES.md section 3), axis 1-5: X Y Z B C
  static const char* const mode_str[MODE_HOME] = {"CANCEL", "SGL BLOCK", "JOG", "MPG", "ZRN", "HOME"};
  static const char axis_str[5u] = {'X', 'Y', 'Z', 'B', 'C'};
  static const char* const step_str[4u] = {"x1", "x10", "x100", "x1k"};
  if((buf != nullptr) && (size != 0u))
  {
    uint8_t mode = panel_sel_check(PANEL_SEL_MODE, conf.sel[PANEL_SEL_MODE]);
    uint8_t axis = panel_sel_check(PANEL_SEL_AXIS, conf.sel[PANEL_SEL_AXIS]);
    uint8_t step = panel_sel_check(PANEL_SEL_RAPID_STEP, conf.sel[PANEL_SEL_RAPID_STEP]);
    char a = ((axis >= 1u) && (axis <= 5u)) ? axis_str[axis - 1u] : '?';
    if((mode == PANEL_SEL_INVALID) || (mode < MODE_CANCEL) || (mode > MODE_HOME))
    {
      (void)snprintf(buf, size, "MODE ?");
    }
    else if(mode == MODE_MPG)
    {
      (void)snprintf(buf, size, "MPG %c %s", a, ((step >= 1u) && (step <= 4u)) ? step_str[step - 1u] : "x?");
    }
    else if((mode == MODE_JOG) || (mode == MODE_ZRN) || (mode == MODE_HOME))
    {
      (void)snprintf(buf, size, "%s %c", mode_str[mode - 1u], a);
    }
    else
    {
      (void)snprintf(buf, size, "%s", mode_str[mode - 1u]);
    }
  }
  return buf;
}
