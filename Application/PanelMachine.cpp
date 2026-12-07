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
// ***   Public: GainControl   *************************************************
// *****************************************************************************
void PanelMachine::GainControl()
{
  GrblComm::GetInstance().GainControl();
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
// ***   Public: GetAxisCount   ************************************************
// *****************************************************************************
uint32_t PanelMachine::GetAxisCount()
{
  return GrblComm::GetInstance().GetNumberOfAxis();
}

// *****************************************************************************
// ***   Public: GetAxisLetter   ***********************************************
// *****************************************************************************
char PanelMachine::GetAxisLetter(uint8_t axis)
{
  // "*" for an axis the controller doesn't have
  return GrblComm::GetInstance().GetAxisName(axis)[0];
}

// *****************************************************************************
// ***   Public: GetAxisScaler   ***********************************************
// *****************************************************************************
int32_t PanelMachine::GetAxisScaler(uint8_t axis)
{
  return GrblComm::GetInstance().GetReportUnitsScaler(axis);
}

// *****************************************************************************
// ***   Public: GetAxisMaxFeedX100   ******************************************
// *****************************************************************************
uint32_t PanelMachine::GetAxisMaxFeedX100(uint8_t axis)
{
  return GrblComm::GetInstance().GetAxisMaxFeedX100(axis);
}

// *****************************************************************************
// ***   Public: FeedToUnitsX100   *********************************************
// *****************************************************************************
uint32_t PanelMachine::FeedToUnitsX100(uint8_t axis, uint32_t mm_per_min)
{
  GrblComm& grbl_comm = GrblComm::GetInstance();
  // Rotary axes are degrees in both systems
  return grbl_comm.IsRotaryAxis(axis) ? (mm_per_min * 100u) : grbl_comm.ConvertMetricFeedToUnitsX100(mm_per_min);
}

// *****************************************************************************
// ***   Public: IsHomingEnabled   *********************************************
// *****************************************************************************
bool PanelMachine::IsHomingEnabled()
{
  return GrblComm::GetInstance().IsHomingEnabled();
}

// *****************************************************************************
// ***   Public: IsSingleAxisHoming   ******************************************
// *****************************************************************************
bool PanelMachine::IsSingleAxisHoming()
{
  return GrblComm::GetInstance().IsSingleAxisHomingEnabled();
}

// *****************************************************************************
// ***   Public: GetHomed   ****************************************************
// *****************************************************************************
IPanelMachine::Homed PanelMachine::GetHomed(uint8_t axis)
{
  // One read: the word is written by the GrblComm task
  uint32_t info = GrblComm::GetInstance().GetHomedInfo();
  Homed homed = HOMED_UNKNOWN;
  if((info & GrblComm::HOMED_KNOWN) == 0u)
  {
    homed = HOMED_UNKNOWN;
  }
  // Per axis if the controller reports the mask, otherwise all axes
  else if((info & GrblComm::HOMED_MASK_VALID) != 0u)
  {
    homed = ((axis < 16u) && ((info & (1u << axis)) != 0u)) ? HOMED_YES : HOMED_NO;
  }
  else
  {
    homed = ((info & GrblComm::HOMED_ALL) != 0u) ? HOMED_YES : HOMED_NO;
  }
  return homed;
}

// *****************************************************************************
// ***   Public: IsSpindleRunning   ********************************************
// *****************************************************************************
bool PanelMachine::IsSpindleRunning()
{
  return GrblComm::GetInstance().IsSpindleRunning();
}

// *****************************************************************************
// ***   Public: GetSpindleRpm   ***********************************************
// *****************************************************************************
uint32_t PanelMachine::GetSpindleRpm()
{
  return GrblComm::GetInstance().GetSpindleActualSpeed();
}

// *****************************************************************************
// ***   Public: IsSpindleRpmMeasured   ****************************************
// *****************************************************************************
bool PanelMachine::IsSpindleRpmMeasured()
{
  return GrblComm::GetInstance().IsSpindleActualSpeedReported();
}

// *****************************************************************************
// ***   Public: GetAuxOutputCount   *******************************************
// *****************************************************************************
int32_t PanelMachine::GetAuxOutputCount()
{
  return GrblComm::GetInstance().GetAuxOutputCount();
}

// *****************************************************************************
// ***   Public: SendLine   ****************************************************
// *****************************************************************************
bool PanelMachine::SendLine(const char* line)
{
  uint32_t id = 0u;
  bool sent = (GrblComm::GetInstance().SendCmd(line, id) == Result::RESULT_OK);
  if(sent) StoreId(id);
  return sent;
}

// *****************************************************************************
// ***   Public: Jog   *********************************************************
// *****************************************************************************
bool PanelMachine::Jog(uint8_t axis, int32_t distance, uint32_t feed_x100)
{
  uint32_t id = 0u;
  bool sent = (GrblComm::GetInstance().Jog(axis, distance, feed_x100, false, &id) == Result::RESULT_OK);
  if(sent) StoreId(id);
  return sent;
}

// *****************************************************************************
// ***   Public: JogToMachineZero   ********************************************
// *****************************************************************************
bool PanelMachine::JogToMachineZero(uint8_t axis, uint32_t feed_x100)
{
  uint32_t id = 0u;
  bool sent = (GrblComm::GetInstance().JogInMachineCoodinates(axis, 0, feed_x100, &id) == Result::RESULT_OK);
  if(sent) StoreId(id);
  return sent;
}

// *****************************************************************************
// ***   Public: GetLineResult   ***********************************************
// *****************************************************************************
IPanelMachine::LineResult PanelMachine::GetLineResult()
{
  LineResult res = LINE_FAILED;
  if(have_id)
  {
    GrblComm::status_t status = GrblComm::GetInstance().GetCmdResult(last_id);
    if(status == GrblComm::Status_Cmd_Not_Executed_Yet)
    {
      res = LINE_PENDING;
    }
    else if(status == GrblComm::Status_OK)
    {
      res = LINE_OK;
    }
    else
    {
      // An error, a lost command, or a later command(the touchscreen) made
      // the answer unknowable: the panel takes it as failed
      res = LINE_FAILED;
    }
  }
  return res;
}

// *****************************************************************************
// ***   Private: StoreId   ****************************************************
// *****************************************************************************
void PanelMachine::StoreId(uint32_t id)
{
  last_id = id;
  have_id = true;
}
