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
//  docs/MODES.md; M5 covers the non-motion part: Reset, Feed Hold, Cycle
//  Start, Optional Stop, Block Delete, Single Block, coolant and overrides.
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
    // ***   Public: Run - one cycle   *****************************************
    // *************************************************************************
    void Run(const PanelLinkCore::Snapshot& s, IPanelMachine& m, uint32_t now_ms);

    // *************************************************************************
    // ***   Public: GetMessage - for the operator, nullptr if none   *********
    // *************************************************************************
    inline const char* GetMessage(void) const {return (msg[0] != '\0') ? msg : nullptr;}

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

    // Message for the operator
    char msg[MSG_LEN + 1u] = {0};

    // *************************************************************************
    // ***   Private: Baseline - link came UP   ********************************
    // *************************************************************************
    void Baseline(const PanelLinkCore::Snapshot& s);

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
    // ***   Private: SetMsg - keep the first(most important) message   *******
    // *************************************************************************
    void SetMsg(const char* text);
};

#endif
