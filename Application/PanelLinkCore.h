//******************************************************************************
//  @file PanelLinkCore.h
//
//  @details Operator panel link: frame receiver and link state, header
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  The part of PanelLink that has no RTOS and no hardware: bytes from the
//  panel UART go in, a Snapshot comes out. Host tests run this class as it is
//  (Tests/host/panel_link.cpp). Protocol: docs/PROTOCOL.md, sections 5 and 6.
//
//  Link state(PROTOCOL.md 6.2):
//   - LOST -> UP after UP_FRAMES valid STATUS frames in a row(consecutive SEQ)
//     without PANEL_FLAG_STARTUP;
//   - UP -> LOST when no valid STATUS came for the timeout(TIMEOUT_MS by
//     default, SetTimeout()), or at once when a
//     frame has PANEL_FLAG_STARTUP(the panel restarted, its inputs aren't
//     valid yet). Every LOST -> UP increments `generation`: a reader baselines
//     press counters and the handwheel again when it changes, so presses and
//     wheel motion during an outage are discarded.
//
//  Two views of the inputs(PROTOCOL.md 6.3):
//   - `latest`: the newest valid STATUS. For stopping actions only(Feed Hold,
//     Reset, E-stop, INPUT_FAULT): a false stop is safe.
//   - `confirmed`: each field takes a new value only when two frames with
//     consecutive SEQ agree on it. For starting actions. After LOST the
//     selectors start as PANEL_SEL_INVALID and the buttons as inactive - the
//     values that produce no motion - until two frames agree; press counters,
//     handwheel count and flags start from the first frame(they are baselines,
//     not commands).
//  Motion needs the link UP and `confirmed` and `latest` to agree: a reader
//  checks both.
//
//******************************************************************************

#ifndef PanelLinkCore_h
#define PanelLinkCore_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelProtocol.h"

// *****************************************************************************
// ***   PanelLinkCore Class   *************************************************
// *****************************************************************************
class PanelLinkCore
{
  public:
    // No valid STATUS for this long: link LOST(5 frame periods of 20 ms).
    // Default; SetTimeout() changes it within TIMEOUT_MIN_MS..TIMEOUT_MAX_MS.
    static constexpr uint32_t TIMEOUT_MS = 100u;
    // At least two frame periods(20 ms) and the chunk timing; at most a second
    static constexpr uint32_t TIMEOUT_MIN_MS = 50u;
    static constexpr uint32_t TIMEOUT_MAX_MS = 1000u;
    // Valid STATUS frames in a row before the link is UP
    static constexpr uint32_t UP_FRAMES = 3u;
    // Frames with another protocol version since the last valid frame before
    // the link is reported as a version mismatch, not as noise
    static constexpr uint32_t MISMATCH_ERRORS = 3u;

    // What a reader sees. Copied as a whole.
    struct Snapshot
    {
      bool up;                   // link UP
      bool seen;                 // a valid STATUS frame was received since start
      bool version_mismatch;     // LOST and frames with another VER arrive
      bool have_hello;           // `hello` holds a received HELLO
      uint32_t generation;       // incremented on every LOST -> UP
      uint32_t status_frames;    // valid STATUS frames, changes with every new one
      uint32_t link_losses;      // UP -> LOST transitions
      uint32_t startup_frames;   // STATUS frames with PANEL_FLAG_STARTUP
      uint32_t bad_payload;      // STATUS/HELLO with values out of range
      panel_status_t latest;     // newest valid STATUS
      panel_status_t confirmed;  // agreed by two consecutive frames, see above
      panel_hello_t hello;       // newest HELLO
      panel_rx_stats_t rx;       // receiver statistics
    };

    // *************************************************************************
    // ***   Public: Init - LOST, all counters zero   **************************
    // *************************************************************************
    void Init(void);

    // *************************************************************************
    // ***   Public: Receive - bytes from the UART, received at now_ms   *******
    // *************************************************************************
    void Receive(const uint8_t* data, uint32_t size, uint32_t now_ms);

    // *************************************************************************
    // ***   Public: Check - timeout, call after Receive() every tick   ********
    // *************************************************************************
    void Check(uint32_t now_ms);

    // *************************************************************************
    // ***   Public: SetTimeout - link timeout, clamped, kept by Init()   *****
    // *************************************************************************
    void SetTimeout(uint32_t ms);

    // *************************************************************************
    // ***   Public: GetTimeout   **********************************************
    // *************************************************************************
    inline uint32_t GetTimeout(void) const {return timeout_ms;}

    // *************************************************************************
    // ***   Public: Get - current state   *************************************
    // *************************************************************************
    inline const Snapshot& Get(void) const {return snap;}

    // *************************************************************************
    // ***   Public: StatusText - short state for the status box   ************
    // *************************************************************************
    // At most STATUS_TEXT_LEN characters
    static const char* StatusText(const Snapshot& s);

    // Longest text StatusText() returns
    static constexpr uint32_t STATUS_TEXT_LEN = 10u;

  private:
    // Receiver of the frame codec
    panel_rx_t rx = {};
    // State published by Get()
    Snapshot snap = {};
    // Valid STATUS frames in a row without STARTUP, up to UP_FRAMES
    uint32_t good_cnt = 0u;
    // A STATUS frame was received and its SEQ is in prev_seq
    bool have_prev = false;
    uint8_t prev_seq = 0u;
    // Time of the last valid STATUS
    uint32_t last_rx_ms = 0u;
    // No valid STATUS for this long: LOST
    uint32_t timeout_ms = TIMEOUT_MS;
    // err_version when the last valid frame arrived
    uint32_t version_errors_at_frame = 0u;

    // *************************************************************************
    // ***   Private: ProcessStatus - one valid STATUS frame   *****************
    // *************************************************************************
    void ProcessStatus(const panel_status_t& status, uint8_t seq, uint32_t now_ms);

    // *************************************************************************
    // ***   Private: Confirm - fields two consecutive frames agree on   *******
    // *************************************************************************
    void Confirm(const panel_status_t& prev, const panel_status_t& cur);

    // *************************************************************************
    // ***   Private: Restart - first frame after LOST: safe values   **********
    // *************************************************************************
    void Restart(const panel_status_t& cur);

    // *************************************************************************
    // ***   Private: Lose - go to LOST   **************************************
    // *************************************************************************
    void Lose(void);
};

#endif
