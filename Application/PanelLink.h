//******************************************************************************
//  @file PanelLink.h
//
//  @details Operator panel link task, header
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Receives the PanelMCU frames on USART6(PA11 TX, PA12 RX - the pins USB had)
//  and publishes a Snapshot(PanelLinkCore.h) other tasks copy with
//  GetSnapshot(). Receive only: nothing is sent to the panel, and this task
//  never talks to the grblHAL controller.
//
//  The UART object is on the heap(new(std::nothrow)): static RAM is full. If
//  it can't be created the link stays LOST and the status box says so.
//
//******************************************************************************

#ifndef PanelLink_h
#define PanelLink_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "DevCore.h"
#include "DevCfg.h"
#include "PanelLinkCore.h"

// *****************************************************************************
// ***   PanelLink Class   *****************************************************
// *****************************************************************************
class PanelLink : public AppTask
{
  public:
    // *************************************************************************
    // ***   Public: Get Instance   ********************************************
    // *************************************************************************
    static PanelLink& GetInstance(void);

    // *************************************************************************
    // ***   Public: InitTask - creates the UART and the task   ****************
    // *************************************************************************
    Result InitTask(UART_HandleTypeDef& huart);

    // *************************************************************************
    // ***   Public: Setup   ***************************************************
    // *************************************************************************
    virtual Result Setup();

    // *************************************************************************
    // ***   Public: TimerExpired   ********************************************
    // *************************************************************************
    virtual Result TimerExpired(uint32_t missed_cnt);

    // *************************************************************************
    // ***   Public: GetSnapshot - copy of the current state   *****************
    // *************************************************************************
    void GetSnapshot(PanelLinkCore::Snapshot& out);

    // *************************************************************************
    // ***   Public: GetStatusText - short state for the status box   *********
    // *************************************************************************
    static inline const char* GetStatusText(const PanelLinkCore::Snapshot& s) {return PanelLinkCore::StatusText(s);}

  private:
    // Task timer period. The panel sends at least every 20 ms.
    static constexpr uint32_t TASK_TIMER_PERIOD_MS = 5u;
    // Bytes read from the UART in one go. At 115200 baud 5 ms bring 58 bytes;
    // the DMA buffer of StHalUart holds 128.
    static constexpr uint32_t READ_CHUNK = 32u;

    // UART on the heap, nullptr if it couldn't be created
    IUart* uart = nullptr;
    // Receiver and link state, used by this task only
    PanelLinkCore core;
    // Published copy, read by other tasks under the mutex
    PanelLinkCore::Snapshot snapshot = {};
    // Protects snapshot
    RtosMutex mutex;

    // *************************************************************************
    // ***   Private: Constructor   ********************************************
    // *************************************************************************
    PanelLink() : AppTask(PANEL_LINK_TASK_STACK_SIZE, PANEL_LINK_TASK_PRIORITY,
                          "PanelLink", 0u, 0u, nullptr, TASK_TIMER_PERIOD_MS, true) {};
};

#endif
