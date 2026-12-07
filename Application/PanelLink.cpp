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

  // What the panel inputs do. Unsigned difference: works across the wrap.
  bool run_ctrl = ((uint32_t)(now_ms - ctrl_ms) >= PanelCtrl::PERIOD_MS);
  if(run_ctrl)
  {
    ctrl_ms = now_ms;
    ctrl.Run(core.Get(), machine, now_ms);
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
