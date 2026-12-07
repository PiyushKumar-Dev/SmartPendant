//******************************************************************************
//  @file IPanelMachine.h
//
//  @details Operator panel: what PanelCtrl needs from the controller link
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  PanelCtrl talks to the grblHAL controller only through this interface, so
//  the host tests can run it against a simulated controller. The firmware
//  implementation is PanelMachine(PanelMachine.h), a thin layer over GrblComm.
//
//******************************************************************************

#ifndef IPanelMachine_h
#define IPanelMachine_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include <stdint.h>

// *****************************************************************************
// ***   IPanelMachine Interface   *********************************************
// *****************************************************************************
class IPanelMachine
{
  public:
    // Controller state, as GrblComm reports it
    enum State : uint8_t
    {
      ST_UNKNOWN = 0, // no status report for 300 ms
      ST_IDLE,
      ST_RUN,
      ST_JOG,
      ST_HOLD,
      ST_ALARM,
      ST_CHECK,
      ST_DOOR,
      ST_TOOL,
      ST_HOME,
      ST_SLEEP
    };

    // grblHAL real-time command bytes the panel sends(grblHAL grbl.h)
    static constexpr uint8_t CMD_FEED_HOLD                 = 0x82u;
    static constexpr uint8_t CMD_JOG_CANCEL                = 0x85u;
    static constexpr uint8_t CMD_STATUS_REPORT_ALL         = 0x87u;
    static constexpr uint8_t CMD_OPTIONAL_STOP_TOGGLE      = 0x88u;
    static constexpr uint8_t CMD_SINGLE_BLOCK_TOGGLE       = 0x89u;
    static constexpr uint8_t CMD_FEED_COARSE_PLUS          = 0x91u;
    static constexpr uint8_t CMD_FEED_COARSE_MINUS         = 0x92u;
    static constexpr uint8_t CMD_FEED_FINE_PLUS            = 0x93u;
    static constexpr uint8_t CMD_FEED_FINE_MINUS           = 0x94u;
    static constexpr uint8_t CMD_RAPID_RESET               = 0x95u; // 100 %
    static constexpr uint8_t CMD_RAPID_MEDIUM              = 0x96u; // 50 %
    static constexpr uint8_t CMD_RAPID_LOW                 = 0x97u; // 25 %
    static constexpr uint8_t CMD_SPINDLE_COARSE_PLUS       = 0x9Au;
    static constexpr uint8_t CMD_SPINDLE_COARSE_MINUS      = 0x9Bu;
    static constexpr uint8_t CMD_SPINDLE_FINE_PLUS         = 0x9Cu;
    static constexpr uint8_t CMD_SPINDLE_FINE_MINUS        = 0x9Du;
    static constexpr uint8_t CMD_COOLANT_FLOOD_TOGGLE      = 0xA0u;

    // Result of the last line command sent through this interface
    enum LineResult : uint8_t
    {
      LINE_PENDING = 0u, // sent, no answer yet
      LINE_OK,           // "ok"
      LINE_FAILED        // error, lost, or another command was sent after it
    };

    // Homed state of one axis
    enum Homed : uint8_t
    {
      HOMED_UNKNOWN = 0u, // no H: field since the last restart or timeout
      HOMED_NO,
      HOMED_YES
    };

    virtual ~IPanelMachine() {};

    // *** State ***************************************************************
    virtual State GetState() = 0;
    // The pendant holds MPG control(or is set to full control)
    virtual bool IsInControl() = 0;
    // 0 while line commands can be sent; otherwise the error that closed the
    // command path(GrblComm drops lines until Reset/Stop/Unlock)
    virtual uint32_t GetErrorCode() = 0;
    // Program Sender is streaming a program: a line sent by the panel would
    // make its tracked command read as failed
    virtual bool IsProgramRunning() = 0;
    // Letter present in the last status report's Pn: field
    virtual bool IsPinActive(char pin) = 0;
    // [SIGNALS:] from $I received; HasSignal(): the controller has a physical
    // input for that letter, and ignores the real-time toggle for it
    virtual bool AreSignalsKnown() = 0;
    virtual bool HasSignal(char signal) = 0;
    // Ov: values in percent
    virtual int32_t GetFeedOverride() = 0;
    virtual int32_t GetRapidOverride() = 0;
    virtual int32_t GetSpindleOverride() = 0;
    // A: field has F
    virtual bool IsCoolantFlood() = 0;
    // Status reports received, and those of them with an Ov: field. Wrapping.
    virtual uint32_t GetStatusCount() = 0;
    virtual uint32_t GetOverrideCount() = 0;

    // *** Axes and motion(M6) *************************************************
    // Axes the controller has([AXS:]) and the letter of each: index 0-5 is
    // X Y Z A B C unless the controller renames them
    virtual uint32_t GetAxisCount() = 0;
    virtual char GetAxisLetter(uint8_t axis) = 0;
    // Integer units per report unit of the axis: 1000(mm, degree) or
    // 10000(inch). Distances below are in these units.
    virtual int32_t GetAxisScaler(uint8_t axis) = 0;
    // Maximum rate($110 + axis) in report units per minute * 100, 0: unknown
    virtual uint32_t GetAxisMaxFeedX100(uint8_t axis) = 0;
    // A feed in mm/min(degree/min for a rotary axis) in report units * 100
    virtual uint32_t FeedToUnitsX100(uint8_t axis, uint32_t mm_per_min) = 0;
    // $22 bit 0 and bit 1(single axis homing commands)
    virtual bool IsHomingEnabled() = 0;
    virtual bool IsSingleAxisHoming() = 0;
    virtual Homed GetHomed(uint8_t axis) = 0;
    // Spindle on in the A: field; actual RPM, 0 if not reported
    virtual bool IsSpindleRunning() = 0;
    virtual uint32_t GetSpindleRpm() = 0;
    // The actual RPM is measured(spindle feedback in the controller); without
    // it GetSpindleRpm() is 0 whatever the spindle does
    virtual bool IsSpindleRpmMeasured() = 0;
    // Free digital outputs reported in [AUX IO:] of $I, -1: not known
    virtual int32_t GetAuxOutputCount() = 0;

    // *** Commands ************************************************************
    // Poll the status also without control(while the panel link is UP)
    virtual void SetPolling(bool on) = 0;
    // Ask for MPG control, the way the MPG button does(PANEL_AUTO_CONTROL).
    // Only while not in control: the software command is a toggle.
    virtual void GainControl() = 0;
    // One real-time byte(CMD_*)
    virtual void Realtime(uint8_t cmd) = 0;
    // Soft reset: also reopens the command path
    virtual void Reset() = 0;
    // Cycle Start: Program Sender's own start on its screen in IDLE,
    // otherwise the real-time cycle start. Never a feed hold.
    virtual void CycleStart() = 0;
    // A line command, terminator included. False if it wasn't queued.
    virtual bool SendLine(const char* line) = 0;
    // Incremental jog(G91) of distance at feed_x100, and a jog to machine
    // zero(G53) of one axis. False if it wasn't queued.
    virtual bool Jog(uint8_t axis, int32_t distance, uint32_t feed_x100) = 0;
    virtual bool JogToMachineZero(uint8_t axis, uint32_t feed_x100) = 0;
    // Result of the last SendLine()/Jog()/JogToMachineZero() that was queued
    virtual LineResult GetLineResult() = 0;
};

#endif
