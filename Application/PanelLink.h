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
//  GetSnapshot(). Receive only: nothing is sent to the panel.
//
//  Every PanelCtrl::PERIOD_MS it runs PanelCtrl, which acts on the controller
//  through GrblComm(PanelMachine), and publishes its message(GetMessage()).
//  Here and not in the Application task, which can block for a long time.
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
#include "PanelCtrl.h"
#include "PanelMachine.h"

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
    // ***   Public: GetMessage - PanelCtrl message, empty if none   **********
    // *************************************************************************
    void GetMessage(char* out, uint32_t size);

    // *************************************************************************
    // ***   Public: GetStatusText - short state for the status box   *********
    // *************************************************************************
    static inline const char* GetStatusText(const PanelLinkCore::Snapshot& s) {return PanelLinkCore::StatusText(s);}

    // *************************************************************************
    // ***   Public: IsEnabled - PANEL_ENABLE as applied   *********************
    // *************************************************************************
    // One byte, written by this task only: read without the mutex
    inline bool IsEnabled(void) const {return enabled;}

    // *************************************************************************
    // ***   Public: GetMpgDiscarded - implausible wheel differences   ********
    // *************************************************************************
    // uint32_t counter(CLAUDE.md invariant): read without the mutex
    inline uint32_t GetMpgDiscarded(void) const {return ctrl.GetMpgDiscarded();}

  private:
    // Task timer period. The panel sends at least every 20 ms.
    static constexpr uint32_t TASK_TIMER_PERIOD_MS = 5u;
    // Bytes read from the UART in one go. At 115200 baud 5 ms bring 58 bytes;
    // the DMA buffer of StHalUart holds 128.
    static constexpr uint32_t READ_CHUNK = 32u;
    // Settings are read again this often: a change in Settings applies
    // without a reboot
    static constexpr uint32_t CONFIG_PERIOD_MS = 1000u;

    // UART on the heap, nullptr if it couldn't be created
    IUart* uart = nullptr;
    // Receiver and link state, used by this task only
    PanelLinkCore core;
    // Published copy, read by other tasks under the mutex
    PanelLinkCore::Snapshot snapshot = {};
    // Protects snapshot and message
    RtosMutex mutex;
    // What the panel inputs do, and its way to the controller
    PanelCtrl ctrl;
    PanelMachine machine;
    // Time of the last PanelCtrl run
    uint32_t ctrl_ms = 0u;
    // Time the settings were read last
    uint32_t config_ms = 0u;
    // PANEL_ENABLE as applied
    bool enabled = true;
    // Published PanelCtrl message, read by other tasks under the mutex
    char message[PanelCtrl::MSG_LEN + 1u] = {0};

    // *************************************************************************
    // ***   Private: LoadConfig - settings into PanelCtrl and the link   *****
    // *************************************************************************
    void LoadConfig(void);

    // *************************************************************************
    // ***   Private: Constructor   ********************************************
    // *************************************************************************
    PanelLink() : AppTask(PANEL_LINK_TASK_STACK_SIZE, PANEL_LINK_TASK_PRIORITY,
                          "PanelLink", 0u, 0u, nullptr, TASK_TIMER_PERIOD_MS, true) {};
};

#endif
