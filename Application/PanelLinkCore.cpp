//******************************************************************************
//  @file PanelLinkCore.cpp
//
//  @details Operator panel link: frame receiver and link state, source
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelLinkCore.h"

// *****************************************************************************
// ***   Public: Init   ********************************************************
// *****************************************************************************
void PanelLinkCore::Init(void)
{
  panel_rx_init(&rx);
  snap = Snapshot{};
  for(uint32_t i = 0u; i < PANEL_SEL_COUNT; i++)
  {
    snap.latest.sel[i] = PANEL_SEL_INVALID;
    snap.confirmed.sel[i] = PANEL_SEL_INVALID;
  }
  good_cnt = 0u;
  have_prev = false;
  prev_seq = 0u;
  last_rx_ms = 0u;
  version_errors_at_frame = 0u;
}

// *****************************************************************************
// ***   Public: Receive   *****************************************************
// *****************************************************************************
void PanelLinkCore::Receive(const uint8_t* data, uint32_t size, uint32_t now_ms)
{
  panel_frame_t frame;
  for(uint32_t i = 0u; i < size; i++)
  {
    // The receiver never fills while every frame is taken after each byte
    (void)panel_rx_put(&rx, data[i]);
    while(panel_rx_get(&rx, &frame))
    {
      version_errors_at_frame = rx.stats.err_version;
      if(frame.type == PANEL_TYPE_STATUS)
      {
        panel_status_t status;
        if(panel_status_decode(frame.payload, frame.len, &status))
        {
          ProcessStatus(status, frame.seq, now_ms);
        }
        else
        {
          snap.bad_payload++;
        }
      }
      else if(frame.type == PANEL_TYPE_HELLO)
      {
        panel_hello_t hello;
        if(panel_hello_decode(frame.payload, frame.len, &hello))
        {
          snap.hello = hello;
          snap.have_hello = true;
        }
        else
        {
          snap.bad_payload++;
        }
      }
      else
      {
        ; // Do nothing - MISRA rule
      }
    }
  }
  snap.rx = rx.stats;
  snap.version_mismatch = (!snap.up) &&
    ((uint32_t)(rx.stats.err_version - version_errors_at_frame) >= MISMATCH_ERRORS);
}

// *****************************************************************************
// ***   Public: Check   *******************************************************
// *****************************************************************************
void PanelLinkCore::Check(uint32_t now_ms)
{
  // Unsigned difference: works across the 49.7 day wrap
  if(snap.seen && ((uint32_t)(now_ms - last_rx_ms) >= timeout_ms))
  {
    Lose();
  }
}

// *****************************************************************************
// ***   Public: SetTimeout   **************************************************
// *****************************************************************************
void PanelLinkCore::SetTimeout(uint32_t ms)
{
  if(ms < TIMEOUT_MIN_MS) ms = TIMEOUT_MIN_MS;
  if(ms > TIMEOUT_MAX_MS) ms = TIMEOUT_MAX_MS;
  timeout_ms = ms;
}

// *****************************************************************************
// ***   Private: ProcessStatus   **********************************************
// *****************************************************************************
void PanelLinkCore::ProcessStatus(const panel_status_t& status, uint8_t seq, uint32_t now_ms)
{
  bool consecutive = have_prev && ((uint8_t)(prev_seq + 1u) == seq);
  // A late frame after a timeout must not be paired with the one before it
  if(snap.seen && ((uint32_t)(now_ms - last_rx_ms) >= timeout_ms))
  {
    Lose();
    consecutive = false;
  }
  have_prev = true;
  prev_seq = seq;
  last_rx_ms = now_ms;
  snap.seen = true;
  snap.status_frames++;

  if((status.flags & PANEL_FLAG_STARTUP) != 0u)
  {
    // The panel restarted: none of its inputs is valid yet. A stopping
    // event, so it acts on this one frame.
    snap.startup_frames++;
    Lose();
    snap.latest = status;
  }
  else
  {
    if(consecutive && (good_cnt != 0u))
    {
      Confirm(snap.latest, status);
      if(good_cnt < UP_FRAMES) good_cnt++;
    }
    else
    {
      // First frame of a run: nothing to pair it with. While UP a lost frame
      // only delays confirmation; the link stays UP until the timeout.
      if(!snap.up) Restart(status);
      good_cnt = 1u;
    }
    snap.latest = status;
    if((!snap.up) && (good_cnt >= UP_FRAMES))
    {
      snap.up = true;
      snap.generation++;
    }
  }
}

// *****************************************************************************
// ***   Private: Confirm   ****************************************************
// *****************************************************************************
void PanelLinkCore::Confirm(const panel_status_t& prev, const panel_status_t& cur)
{
  panel_status_t& c = snap.confirmed;
  // Per button: bits equal in both frames take the new level
  uint16_t agree = (uint16_t)~(prev.buttons ^ cur.buttons);
  c.buttons = (uint16_t)((c.buttons & (uint16_t)~agree) | (cur.buttons & agree));
  for(uint32_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    if(prev.press_cnt[i] == cur.press_cnt[i]) c.press_cnt[i] = cur.press_cnt[i];
  }
  for(uint32_t i = 0u; i < PANEL_SEL_COUNT; i++)
  {
    if(prev.sel[i] == cur.sel[i]) c.sel[i] = cur.sel[i];
  }
  if(prev.mpg_count == cur.mpg_count) c.mpg_count = cur.mpg_count;
  if(prev.flags == cur.flags) c.flags = cur.flags;
}

// *****************************************************************************
// ***   Private: Restart   ****************************************************
// *****************************************************************************
void PanelLinkCore::Restart(const panel_status_t& cur)
{
  panel_status_t& c = snap.confirmed;
  // Baselines from this frame
  c = cur;
  // Commands: the values that produce no motion until two frames agree
  c.buttons = 0u;
  for(uint32_t i = 0u; i < PANEL_SEL_COUNT; i++)
  {
    c.sel[i] = PANEL_SEL_INVALID;
  }
}

// *****************************************************************************
// ***   Private: Lose   *******************************************************
// *****************************************************************************
void PanelLinkCore::Lose(void)
{
  if(snap.up) snap.link_losses++;
  snap.up = false;
  good_cnt = 0u;
}

// *****************************************************************************
// ***   Public: StatusText   **************************************************
// *****************************************************************************
const char* PanelLinkCore::StatusText(const Snapshot& s)
{
  const char* text = "PANEL LOST";
  if(s.up)
  {
    if((s.latest.flags & PANEL_FLAG_INPUT_FAULT) != 0u) text = "PANEL FLT";
    else if((s.latest.flags & PANEL_FLAG_SIM) != 0u) text = "PANEL SIM";
    else text = "PANEL OK";
  }
  else if(s.version_mismatch)
  {
    text = "PANEL VER?";
  }
  else if(!s.seen)
  {
    text = "NO PANEL";
  }
  else
  {
    ; // Do nothing - MISRA rule
  }
  return text;
}
