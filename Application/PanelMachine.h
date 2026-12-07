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
    void GainControl() override;
    void Realtime(uint8_t cmd) override;
    void Reset() override;
    void CycleStart() override;
    bool SendLine(const char* line) override;
    uint32_t GetAxisCount() override;
    char GetAxisLetter(uint8_t axis) override;
    int32_t GetAxisScaler(uint8_t axis) override;
    uint32_t GetAxisMaxFeedX100(uint8_t axis) override;
    uint32_t FeedToUnitsX100(uint8_t axis, uint32_t mm_per_min) override;
    bool IsHomingEnabled() override;
    bool IsSingleAxisHoming() override;
    Homed GetHomed(uint8_t axis) override;
    bool IsSpindleRunning() override;
    uint32_t GetSpindleRpm() override;
    bool IsSpindleRpmMeasured() override;
    int32_t GetAuxOutputCount() override;
    bool Jog(uint8_t axis, int32_t distance, uint32_t feed_x100) override;
    bool JogToMachineZero(uint8_t axis, uint32_t feed_x100) override;
    LineResult GetLineResult() override;

  private:
    // ID of the last line queued by the panel(GrblComm::GetCmdResult())
    uint32_t last_id = 0u;
    bool have_id = false;

    // *************************************************************************
    // ***   Private: StoreId   ************************************************
    // *************************************************************************
    void StoreId(uint32_t id);
};

#endif
