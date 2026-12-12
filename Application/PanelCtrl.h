//******************************************************************************
//  @file PanelCtrl.h
//
//  @details Operator panel: what the panel inputs do, header
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Pure logic, no RTOS: PanelLink calls Run() every PERIOD_MS with its
//  snapshot, and PanelCtrl acts through IPanelMachine. Host tests run it
//  against a simulated controller(Tests/host/panel_ctrl.cpp). The behaviour is
//  docs/MODES.md: Reset, Feed Hold, Cycle Start, Optional Stop, Block Delete,
//  Single Block, coolant and overrides(M5); Jog, MPG, ZRN, Home, Manual
//  Rapid and the aux outputs Lube and Tool Declamp(M6).
//
//  Line commands($J, $H, M64/M65, $B) go one at a time: the next one only
//  after the controller answered the last(GetLineResult()). Jog keeps at most
//  two short segments queued in the controller, so a lost jog cancel(0x85)
//  lets the axis run on by two segments at most.
//
//  Frame trust(PROTOCOL.md 6.3): stopping actions(Reset, Feed Hold) use the
//  newest frame, everything that starts something uses the confirmed view.
//  A "press" is an advance of the button's press counter in that view; the
//  counters are baselined whenever the link comes UP, so presses made while
//  the link was down are discarded.
//
//  Nothing here is safety-rated. The panel only asks grblHAL to do things
//  that grblHAL then checks itself.
//
//******************************************************************************

#ifndef PanelCtrl_h
#define PanelCtrl_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelLinkCore.h"
#include "IPanelMachine.h"

// *****************************************************************************
// ***   PanelCtrl Class   *****************************************************
// *****************************************************************************
class PanelCtrl
{
  public:
    // Run() period
    static constexpr uint32_t PERIOD_MS = 10u;
    // Toggle and coolant loops: at most one try per this time, and only after
    // two new status reports(the first may have been requested before the
    // byte arrived)
    static constexpr uint32_t SYNC_RETRY_MS = 300u;
    static constexpr uint32_t SYNC_REPORTS = 2u;
    // Tries before a loop gives up and reports "no feedback"
    static constexpr uint32_t SYNC_TRIES = 3u;
    // Override loops: no new Ov: value for this long after a step - give up
    static constexpr uint32_t OVERRIDE_TIMEOUT_MS = 1000u;
    // Override difference from which coarse(10 %) steps are used
    static constexpr int32_t OVERRIDE_COARSE = 10;
    // Longest message, without the terminator(fits the status box line)
    static constexpr uint32_t MSG_LEN = 22u;
    // Jog segment: this long at the jog feed; at most two are queued
    static constexpr uint32_t SEG_MS = 60u;
    // MPG: counts per second the wheel can make(10 turns/s at x4 decoding of
    // 100 PPR) plus time slack for frame jitter; a larger difference is
    // discarded(PROTOCOL.md 6.3)
    static constexpr uint32_t MPG_MAX_COUNTS_PER_S = 4000u;
    static constexpr uint32_t MPG_SLACK_MS = 20u;
    // MPG: detents waiting to be sent are limited to this much travel at the
    // MPG feed; more are dropped, so the axis stops soon after the wheel
    static constexpr uint32_t MPG_LAG_MS = 200u;
    // No answer to a line for this long: taken as failed. A motion line is
    // cancelled instead and still waited for($H is answered after homing).
    static constexpr uint32_t LINE_TIMEOUT_MS = 2000u;
    // Jog cancel sent again this many times while the controller stays in JOG
    static constexpr uint32_t CANCEL_TRIES = 20u;
    // Full status report(for H:) asked at most this often
    static constexpr uint32_t HOMED_REQUEST_MS = 1000u;
    // A refused press is explained this long
    static constexpr uint32_t EVENT_MS = 2000u;

    // Settings(MODES.md section 7; read from NVM by the caller, M7)
    // Setting limits(SetConfig() clamps, the Settings screen offers these)
    static constexpr uint32_t MAX_FEED = 100000u;              // mm/min
    static constexpr uint32_t MAX_COUNTS_PER_DETENT = 16u;
    static constexpr int32_t MAX_AUX_PORT = 31;                // -1: disabled
    static constexpr uint32_t MAX_DECLAMP_DELAY_MS = 60000u;

    struct Config
    {
      uint32_t jog_feed = 1000u;          // mm/min(degree/min rotary)
      uint32_t zrn_feed = 1000u;          // mm/min(degree/min rotary)
      uint32_t counts_per_detent = 4u;    // MPG
      int32_t lube_port = 0;              // aux output, -1: disabled
      int32_t declamp_port = 1;           // aux output, -1: disabled
      uint32_t declamp_delay_ms = 5000u;  // spindle off this long before declamp
      bool auto_control = false;          // take control when the link comes UP
      bool enabled = true;                // false: the link is treated as LOST
    };

    // Mode selector positions(MODES.md section 3)
    enum Mode : uint8_t
    {
      MODE_CANCEL = 1u,
      MODE_SINGLE_BLOCK = 2u,
      MODE_JOG = 3u,
      MODE_MPG = 4u,
      MODE_ZRN = 5u,
      MODE_HOME = 6u
    };

    // *************************************************************************
    // ***   Public: Init   ****************************************************
    // *************************************************************************
    void Init(void);

    // *************************************************************************
    // ***   Public: SetConfig - settings, kept by Init()   ********************
    // *************************************************************************
    void SetConfig(const Config& c);

    // *************************************************************************
    // ***   Public: GetConfig - settings as applied(clamped)   ***************
    // *************************************************************************
    inline const Config& GetConfig(void) const {return cfg;}

    // *************************************************************************
    // ***   Public: Run - one cycle   *****************************************
    // *************************************************************************
    void Run(const PanelLinkCore::Snapshot& s, IPanelMachine& m, uint32_t now_ms);

    // *************************************************************************
    // ***   Public: GetMessage - for the operator, nullptr if none   *********
    // *************************************************************************
    inline const char* GetMessage(void) const {return (msg[0] != '\0') ? msg : nullptr;}

    // *************************************************************************
    // ***   Public: GetMpgDiscarded - implausible wheel differences   ********
    // *************************************************************************
    inline uint32_t GetMpgDiscarded(void) const {return mpg_discarded;}

    // *************************************************************************
    // ***   Public: GetKnobCount - the handwheel as the pendant's knob   ******
    // *************************************************************************
    // * Cumulative, wrapping count of whole detents turned while the link is UP
    // * and the Mode selector is valid and not MPG; for InputDrv::SetKnobCount().
    // * The panel handwheel is the only one: in MPG mode it jogs and the knob
    // * stands still, in every other mode it is the knob and moves nothing.
    inline int32_t GetKnobCount(void) const {return knob_count;}

    // *************************************************************************
    // ***   Public: SetScreenClaim - a pendant screen wants the wheel   *******
    // *************************************************************************
    // * Set before Run(): a pendant screen moves the machine with the wheel
    // * (jog screen with an axis picked, rotary table Z/radius/arc). In MPG
    // * mode the panel's own MPG then stops and the clicks go to the screen
    // * through GetWheelMotionCount(); never both at once.
    inline void SetScreenClaim(bool claim) {screen_claim = claim;}

    // *************************************************************************
    // ***   Public: GetWheelMotionCount - clicks for the screen's motion   ****
    // *************************************************************************
    // * Cumulative, wrapping count of whole detents turned while the clicks go
    // * to the claiming screen(IsWheelPassed()); for InputDrv::SetWheelMotion().
    inline int32_t GetWheelMotionCount(void) const {return wheel_count;}

    // *************************************************************************
    // ***   Public: IsWheelPassed - the wheel moves a pendant screen's axis   *
    // *************************************************************************
    // * MPG mode, a screen claims the wheel, motion allowed and the panel's own
    // * MPG motion finished. Only then does GetWheelMotionCount() advance.
    inline bool IsWheelPassed(void) const {return passing;}

    // *************************************************************************
    // ***   Public: ModeText - mode, axis and MPG step for the status box   ***
    // *************************************************************************
    // From the confirmed selectors, e.g. "JOG X", "MPG Z x100", "MODE ?".
    // At most MODE_TEXT_LEN characters.
    static const char* ModeText(const panel_status_t& conf, char* buf, uint32_t size);

    // Longest text ModeText() returns
    static constexpr uint32_t MODE_TEXT_LEN = 10u;

  private:
    // A switch the controller should follow(toggles, coolant)
    struct Sync
    {
      bool active;       // there is a target to reach
      bool target;
      bool waiting;      // a command was sent, its effect not seen yet
      bool failed;       // SYNC_TRIES without effect: stopped
      uint32_t tries;
      uint32_t sent_ms;
      uint32_t sent_cnt; // status count when sent
    };

    // An override value the controller should follow
    struct Override
    {
      int32_t target;    // 0: none yet
      bool waiting;
      bool failed;
      int32_t sent_value;
      uint32_t sent_ms;
      uint32_t sent_cnt; // override report count when sent
    };

    // What the panel is doing with the axes
    enum Motion : uint8_t
    {
      MOTION_NONE = 0u,
      MOTION_JOG,
      MOTION_MPG,
      MOTION_ZRN,
      MOTION_HOME
    };

    // What the line in flight is for
    enum LineUse : uint8_t
    {
      LINE_NONE = 0u,
      LINE_MOTION,
      LINE_AUX,
      LINE_OTHER
    };

    // Aux outputs
    enum AuxIdx : uint8_t
    {
      AUX_LUBE = 0u,
      AUX_DECLAMP,
      AUX_CNT
    };

    // One aux output
    struct Aux
    {
      bool latch;        // pressed, and held since
      bool want;         // output should be on
      bool on;           // M64 sent and no M65 accepted since: may be on
    };

    Config cfg = {};

    // Link generation the baselines belong to, 0: none yet
    uint32_t generation = 0u;
    // Press counters already acted on: newest frame and confirmed view
    uint8_t seen_latest[PANEL_BTN_COUNT] = {0u};
    uint8_t seen_confirmed[PANEL_BTN_COUNT] = {0u};
    // Coolant switch level the last cycle(it acts on changes only)
    bool coolant_level = false;

    Sync opt_stop = {};
    Sync block_delete = {};
    Sync single_block = {};
    Sync coolant = {};
    Override feed = {};
    Override spindle = {};
    Override rapid = {};

    // Motion
    Motion motion = MOTION_NONE;
    uint8_t motion_axis = 0u;
    int32_t jog_dir = 0;
    // Jog + and Jog - pressed and held since(a start needs a new press)
    bool jog_latch[2u] = {false, false};
    // Estimated time the queued motion ends(jog segments, MPG moves), and
    // the time of the motion line in flight, added when it is answered
    uint32_t queue_end_ms = 0u;
    uint32_t line_motion_ms = 0u;
    // After a stop: no new motion until the controller is out of JOG; the
    // cancel is repeated while it stays in JOG
    bool settling = false;
    uint32_t settle_cnt = 0u;
    uint32_t cancel_ms = 0u;
    uint32_t cancel_tries = 0u;
    // now_ms of the current Run()
    uint32_t run_ms = 0u;
    // Status count when the last motion line was answered
    uint32_t done_cnt = 0u;
    // Send 0x85 again when the line in flight is answered: it may have
    // reached the controller after the first one
    bool cancel_after_ack = false;
    // Last valid Manual Rapid percentage(rapid selector 1-3)
    uint32_t manual_rapid_pct = 100u;
    // Last full status report request(H:)
    uint32_t homed_req_ms = 0u;
    bool homed_req_sent = false;

    // Line in flight
    LineUse line_use = LINE_NONE;
    uint32_t line_ms = 0u;
    uint8_t line_aux = 0u;
    bool line_aux_on = false;

    // MPG: count, frame counter and time of the last frame used
    int32_t mpg_base = 0;
    uint32_t mpg_frames = 0u;
    uint32_t mpg_ms = 0u;
    // Counts not yet a whole detent, detents not yet sent
    int32_t mpg_counts = 0;
    int32_t mpg_pending = 0;
    uint32_t mpg_discarded = 0u;
    // Knob: counts not yet a whole detent, cumulative detents
    int32_t knob_counts = 0;
    int32_t knob_count = 0;
    // Wheel passed to a pendant screen: claim, state, part detent, detents
    bool screen_claim = false;
    bool passing = false;
    int32_t wheel_counts = 0;
    int32_t wheel_count = 0;

    // Confirmed mode and axis selector positions last cycle
    uint8_t prev_mode = PANEL_SEL_INVALID;
    uint8_t prev_axis = PANEL_SEL_INVALID;

    // PANEL_AUTO_CONTROL: control is still to be asked for in this link UP
    bool auto_pending = false;
    // The panel was disabled: baseline again when it is enabled(presses and
    // wheel motion meanwhile are discarded, as after a link loss)
    bool rebaseline = false;

    // Aux outputs and the declamp spin-down wait
    Aux aux[AUX_CNT] = {};
    uint32_t spindle_off_ms = 0u;

    // Message for the operator
    char msg[MSG_LEN + 1u] = {0};
    // Why the last press was refused, shown EVENT_MS
    char event[MSG_LEN + 1u] = {0};
    uint32_t event_ms = 0u;

    // *************************************************************************
    // ***   Private: Baseline - link came UP   ********************************
    // *************************************************************************
    void Baseline(const PanelLinkCore::Snapshot& s, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: Pressed - press counter advanced since seen[]   *********
    // *************************************************************************
    static bool Pressed(const panel_status_t& st, uint8_t seen[PANEL_BTN_COUNT], uint32_t btn);

    // *************************************************************************
    // ***   Private: SyncStep - true if the command has to be sent now   ******
    // *************************************************************************
    static bool SyncStep(Sync& s, bool actual, uint32_t now_ms, uint32_t status_cnt);

    // *************************************************************************
    // ***   Private: SetTarget - new target restarts the loop   ***************
    // *************************************************************************
    static void SetTarget(Sync& s, bool target);

    // *************************************************************************
    // ***   Private: Toggle - one real-time switch(Optional Stop, Single Block)
    // *************************************************************************
    void Toggle(Sync& s, IPanelMachine& m, char letter, uint8_t cmd, uint32_t now_ms, const char* name);

    // *************************************************************************
    // ***   Private: BlockDelete - $B, a line command   ***********************
    // *************************************************************************
    void BlockDelete(IPanelMachine& m, IPanelMachine::State st, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: Coolant - flood, on switch changes   *********************
    // *************************************************************************
    void Coolant(IPanelMachine& m, IPanelMachine::State st, bool level, bool stopped, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: OverrideStep - one step towards the target   *************
    // *************************************************************************
    // Returns the step(-2 coarse minus .. +2 coarse plus, 0 nothing to send)
    static int32_t OverrideStep(Override& o, int32_t actual, uint32_t now_ms, uint32_t ov_cnt);

    // *************************************************************************
    // ***   Private: Overrides - feed, spindle and rapid   ********************
    // *************************************************************************
    void Overrides(const panel_status_t& c, IPanelMachine& m, uint8_t mode, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: CheckLine - answer to the line in flight   ***************
    // *************************************************************************
    void CheckLine(IPanelMachine& m, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: StopMotion - jog cancel if the panel moves an axis   ****
    // *************************************************************************
    void StopMotion(IPanelMachine& m);

    // *************************************************************************
    // ***   Private: AxisOf - axis index of a selector position   ************
    // *************************************************************************
    // false and a message for an invalid position or a missing axis
    bool AxisOf(IPanelMachine& m, uint8_t pos, uint8_t& axis, bool show);

    // *************************************************************************
    // ***   Private: JogFeed - jog feed of the axis, report units * 100   ****
    // *************************************************************************
    uint32_t JogFeed(IPanelMachine& m, uint8_t axis, bool manual_rapid);

    // *************************************************************************
    // ***   Private: SendMotion - a motion line, true if queued   ************
    // *************************************************************************
    bool SendMotion(bool sent, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: Jog - Jog mode   *****************************************
    // *************************************************************************
    void Jog(IPanelMachine& m, const panel_status_t& c, bool axis_ok, uint8_t axis, bool can_move, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: CancelWheel - a screen lost the wheel   *******************
    // *************************************************************************
    void CancelWheel(IPanelMachine& m, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: Mpg - wheel counts, MPG moves and the knob   *************
    // *************************************************************************
    // * knob: the wheel is the pendant's knob this cycle(valid mode, not MPG)
    void Mpg(const PanelLinkCore::Snapshot& s, IPanelMachine& m, uint8_t mode, bool axis_ok, uint8_t axis,
             bool can_move, bool knob, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: Reference - ZRN and Home modes   *************************
    // *************************************************************************
    void Reference(IPanelMachine& m, IPanelMachine::State st, uint8_t mode, bool axis_ok, uint8_t axis,
                   bool pressed, bool blocked, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: AuxOutputs - Lube and Tool Declamp   *********************
    // *************************************************************************
    void AuxOutputs(IPanelMachine& m, IPanelMachine::State st, const panel_status_t* c, const bool* pressed,
                    uint8_t mode, bool stopped, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: AuxRefusal - why an aux output can't be on, or nullptr   *
    // *************************************************************************
    const char* AuxRefusal(IPanelMachine& m, IPanelMachine::State st, uint32_t i, uint8_t mode, bool stopped,
                           uint32_t now_ms, char* tmp, uint32_t tmp_size);

    // *************************************************************************
    // ***   Private: AuxMessage - an output may be on and shouldn't be   ******
    // *************************************************************************
    void AuxMessage(IPanelMachine& m);

    // *************************************************************************
    // ***   Private: AnyAuxOn - an aux output may be on   *********************
    // *************************************************************************
    bool AnyAuxOn(void) const;

    // *************************************************************************
    // ***   Private: SetEvent - explain a refused press   *********************
    // *************************************************************************
    void SetEvent(const char* text, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: SetMsg - keep the first(most important) message   *******
    // *************************************************************************
    void SetMsg(const char* text);
};

#endif
