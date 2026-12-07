//******************************************************************************
//  @file PanelMachine.h
//
//  @details Operator panel: IPanelMachine over GrblComm, header
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Called from the PanelLink task. Getters read GrblComm fields(32-bit loads,
//  like SettingsScr does); commands go through GrblComm's queue, which is
//  safe from any task. Cycle Start on the Program Sender screen is passed to
//  the Application task, which owns the screens.
//
//******************************************************************************

#ifndef PanelMachine_h
#define PanelMachine_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "IPanelMachine.h"

// *****************************************************************************
// ***   PanelMachine Class   **************************************************
// *****************************************************************************
class PanelMachine : public IPanelMachine
{
  public:
    State GetState() override;
    bool IsInControl() override;
    uint32_t GetErrorCode() override;
    bool IsProgramRunning() override;
    bool IsPinActive(char pin) override;
    bool AreSignalsKnown() override;
    bool HasSignal(char signal) override;
    int32_t GetFeedOverride() override;
    int32_t GetRapidOverride() override;
    int32_t GetSpindleOverride() override;
    bool IsCoolantFlood() override;
    uint32_t GetStatusCount() override;
    uint32_t GetOverrideCount() override;
    void SetPolling(bool on) override;
    void Realtime(uint8_t cmd) override;
    void Reset() override;
    void CycleStart() override;
    bool SendLine(const char* line) override;
};

#endif
