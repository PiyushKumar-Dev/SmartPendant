//******************************************************************************
//  @file PanelMachine.cpp
//
//  @details Operator panel: IPanelMachine over GrblComm, source
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelMachine.h"
#include "GrblComm.h"
#include "Application.h"
#include "ProgramSender.h"

// The panel's states mirror GrblComm's, in the same order
static_assert((uint32_t)IPanelMachine::ST_SLEEP == (uint32_t)GrblComm::SLEEP, "IPanelMachine::State order");
static_assert((uint32_t)IPanelMachine::ST_TOOL == (uint32_t)GrblComm::TOOL, "IPanelMachine::State order");
static_assert((uint32_t)IPanelMachine::ST_ALARM == (uint32_t)GrblComm::ALARM, "IPanelMachine::State order");
static_assert((uint32_t)GrblComm::STATE_CNT == (uint32_t)IPanelMachine::ST_SLEEP + 1u, "IPanelMachine::State order");

// *****************************************************************************
// ***   Public: GetState   ****************************************************
// *****************************************************************************
IPanelMachine::State PanelMachine::GetState()
{
  GrblComm::state_t st = GrblComm::GetInstance().GetState();
  return (st < GrblComm::STATE_CNT) ? (State)st : ST_UNKNOWN;
}

// *****************************************************************************
// ***   Public: IsInControl   *************************************************
// *****************************************************************************
bool PanelMachine::IsInControl()
{
  return GrblComm::GetInstance().IsInControl();
}

// *****************************************************************************
// ***   Public: GetErrorCode   ************************************************
// *****************************************************************************
uint32_t PanelMachine::GetErrorCode()
{
  GrblComm::status_t status = GrblComm::GetInstance().GetStatusCode();
  return (status == GrblComm::Status_OK) ? 0u : (uint32_t)status;
}

// *****************************************************************************
// ***   Public: IsProgramRunning   ********************************************
// *****************************************************************************
bool PanelMachine::IsProgramRunning()
{
  return ProgramSender::GetInstance().IsRunning();
}

// *****************************************************************************
// ***   Public: IsPinActive   *************************************************
// *****************************************************************************
bool PanelMachine::IsPinActive(char pin)
{
  return GrblComm::GetInstance().IsPinActive(pin);
}

// *****************************************************************************
// ***   Public: AreSignalsKnown   *********************************************
// *****************************************************************************
bool PanelMachine::AreSignalsKnown()
{
  return GrblComm::GetInstance().AreSignalsKnown();
}

// *****************************************************************************
// ***   Public: HasSignal   ***************************************************
// *****************************************************************************
bool PanelMachine::HasSignal(char signal)
{
  return GrblComm::GetInstance().HasSignal(signal);
}

// *****************************************************************************
// ***   Public: GetFeedOverride   *********************************************
// *****************************************************************************
int32_t PanelMachine::GetFeedOverride()
{
  return GrblComm::GetInstance().GetFeedOverride();
}

// *****************************************************************************
// ***   Public: GetRapidOverride   ********************************************
// *****************************************************************************
int32_t PanelMachine::GetRapidOverride()
{
  return GrblComm::GetInstance().GetRapidOverride();
}

// *****************************************************************************
// ***   Public: GetSpindleOverride   ******************************************
// *****************************************************************************
int32_t PanelMachine::GetSpindleOverride()
{
  return GrblComm::GetInstance().GetSpeedOverride();
}

// *****************************************************************************
// ***   Public: IsCoolantFlood   **********************************************
// *****************************************************************************
bool PanelMachine::IsCoolantFlood()
{
  return GrblComm::GetInstance().GetCoolantFlood();
}

// *****************************************************************************
// ***   Public: GetStatusCount   **********************************************
// *****************************************************************************
uint32_t PanelMachine::GetStatusCount()
{
  return GrblComm::GetInstance().GetStatusCount();
}

// *****************************************************************************
// ***   Public: GetOverrideCount   ********************************************
// *****************************************************************************
uint32_t PanelMachine::GetOverrideCount()
{
  return GrblComm::GetInstance().GetOverrideCount();
}

// *****************************************************************************
// ***   Public: SetPolling   **************************************************
// *****************************************************************************
void PanelMachine::SetPolling(bool on)
{
  GrblComm::GetInstance().SetPanelPolling(on);
}

// *****************************************************************************
// ***   Public: Realtime   ****************************************************
// *****************************************************************************
void PanelMachine::Realtime(uint8_t cmd)
{
  (void)GrblComm::GetInstance().SendRealTimeCmd(cmd);
}

// *****************************************************************************
// ***   Public: Reset   *******************************************************
// *****************************************************************************
void PanelMachine::Reset()
{
  (void)GrblComm::GetInstance().Reset();
}

// *****************************************************************************
// ***   Public: CycleStart   **************************************************
// *****************************************************************************
void PanelMachine::CycleStart()
{
  Application::GetInstance().PanelCycleStart();
}

// *****************************************************************************
// ***   Public: SendLine   ****************************************************
// *****************************************************************************
bool PanelMachine::SendLine(const char* line)
{
  return GrblComm::GetInstance().SendCmd(line) == Result::RESULT_OK;
}
