//******************************************************************************
//  @file PanelLink.cpp
//
//  @details Operator panel link task, source
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelLink.h"
#include "NVM.h"
#include "InputDrv.h"

#include <new>
#include <cstdio>

// *****************************************************************************
// ***   Public: Get Instance   ************************************************
// *****************************************************************************
PanelLink& PanelLink::GetInstance(void)
{
  // This class is static and declared here
  static PanelLink panel_link;
  // Return reference to class
  return panel_link;
}

// *****************************************************************************
// ***   Public: InitTask   ****************************************************
// *****************************************************************************
Result PanelLink::InitTask(UART_HandleTypeDef& huart)
{
  core.Init();
  snapshot = core.Get();
  ctrl.Init();
  // NVM::Init() has read the settings before the scheduler started
  LoadConfig();
  // Heap: static RAM is full. Without it the link stays LOST.
  StHalUart* hal_uart = new(std::nothrow) StHalUart(huart);
  if(hal_uart != nullptr)
  {
    uart = hal_uart;
  }
  // Task runs without the UART too: it keeps reporting LOST
  return AppTask::InitTask();
}

// *****************************************************************************
// ***   Public: Setup   *******************************************************
// *****************************************************************************
Result PanelLink::Setup()
{
  if(uart != nullptr)
  {
    // Set the baud rate and start the receive DMA
    (void)uart->SetBaudRate(PANEL_PROTO_BAUD);
    (void)uart->Init();
  }
  return Result::RESULT_OK;
}

// *****************************************************************************
// ***   Public: TimerExpired   ************************************************
// *****************************************************************************
Result PanelLink::TimerExpired(uint32_t missed_cnt)
{
  (void)missed_cnt;
  uint32_t now_ms = RtosTick::GetTimeMs();
  if(uart != nullptr)
  {
    uint8_t buf[READ_CHUNK];
    uint32_t size;
    // Everything received since the last tick, a chunk at a time. Bounded:
    // the DMA buffer holds 4 chunks.
    for(uint32_t i = 0u; i < 4u; i++)
    {
      size = NumberOf(buf);
      (void)uart->Read(buf, size);
      core.Receive(buf, size, now_ms);
      if(size < NumberOf(buf)) break;
    }
  }
  core.Check(now_ms);

  // Settings changed in the Settings screen apply within a second
  if((uint32_t)(now_ms - config_ms) >= CONFIG_PERIOD_MS)
  {
    config_ms = now_ms;
    LoadConfig();
  }

  // What the panel inputs do. Unsigned difference: works across the wrap.
  bool run_ctrl = ((uint32_t)(now_ms - ctrl_ms) >= PanelCtrl::PERIOD_MS);
  if(run_ctrl)
  {
    ctrl_ms = now_ms;
    // The panel handwheel is the only one: a pendant screen may claim it for
    // its motion(passed in MPG mode only), otherwise it is the knob
    ctrl.SetScreenClaim(InputDrv::GetInstance().IsWheelClaimed());
    ctrl.Run(core.Get(), machine, now_ms);
    InputDrv::GetInstance().SetKnobCount(ctrl.GetKnobCount());
    InputDrv::GetInstance().SetWheelMotion(ctrl.GetWheelMotionCount(), ctrl.IsWheelPassed());
  }

  // Publish
  if(mutex.Lock() == Result::RESULT_OK)
  {
    snapshot = core.Get();
    if(run_ctrl)
    {
      const char* msg = ctrl.GetMessage();
      (void)snprintf(message, sizeof(message), "%s", (msg != nullptr) ? msg : "");
    }
    (void)mutex.Release();
  }
  return Result::RESULT_OK;
}

// *****************************************************************************
// ***   Private: LoadConfig   *************************************************
// *****************************************************************************
void PanelLink::LoadConfig(void)
{
  // Values are 32 bit words written by the Application task: each read is
  // whole(the same as FramedUart's settings). Out of range values are
  // clamped by the receivers.
  NVM& nvm = NVM::GetInstance();
  PanelCtrl::Config c;
  c.jog_feed = (uint32_t)nvm.GetValue(NVM::PANEL_JOG_FEED);
  c.zrn_feed = (uint32_t)nvm.GetValue(NVM::PANEL_ZRN_FEED);
  c.counts_per_detent = (uint32_t)nvm.GetValue(NVM::PANEL_MPG_COUNTS_PER_DETENT);
  c.lube_port = nvm.GetValue(NVM::PANEL_AUX_LUBE_PORT);
  c.declamp_port = nvm.GetValue(NVM::PANEL_AUX_DECLAMP_PORT);
  c.declamp_delay_ms = (uint32_t)nvm.GetValue(NVM::PANEL_DECLAMP_DELAY_MS);
  c.auto_control = (nvm.GetValue(NVM::PANEL_AUTO_CONTROL) != 0);
  c.enabled = (nvm.GetValue(NVM::PANEL_ENABLE) != 0);
  ctrl.SetConfig(c);
  core.SetTimeout((uint32_t)nvm.GetValue(NVM::PANEL_TIMEOUT_MS));
  enabled = c.enabled;
}

// *****************************************************************************
// ***   Public: GetMessage   **************************************************
// *****************************************************************************
void PanelLink::GetMessage(char* out, uint32_t size)
{
  if(size != 0u)
  {
    out[0] = '\0';
    if(mutex.Lock() == Result::RESULT_OK)
    {
      (void)snprintf(out, size, "%s", message);
      (void)mutex.Release();
    }
  }
}

// *****************************************************************************
// ***   Public: GetSnapshot   *************************************************
// *****************************************************************************
void PanelLink::GetSnapshot(PanelLinkCore::Snapshot& out)
{
  if(mutex.Lock() == Result::RESULT_OK)
  {
    out = snapshot;
    (void)mutex.Release();
  }
  else
  {
    // Fail closed: a reader that can't get the state sees no link
    out = PanelLinkCore::Snapshot{};
  }
}
