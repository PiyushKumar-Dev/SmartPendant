//******************************************************************************
//  @file PanelProtocol.h
//
//  @details PanelProtocol: operator panel link(PanelMCU -> SmartPendant),
//           wire format, frame builder, frame receiver and payload codecs
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Shared header. SmartPendant/Application/PanelProtocol.h and
//  PanelMCU/App/PanelProtocol.h are byte-identical copies; tools/check_shared.sh
//  compares them. Plain C11 that also compiles as C++(the pendant includes it
//  from C++). The normative description is docs/PROTOCOL.md; when the two
//  disagree, this file is right and the document gets fixed.
//
//  Design summary:
//   - Frame: SOF(0xA5) | VER | TYPE | SEQ | LEN | PAYLOAD[LEN] | CRC16 lo | hi
//     CRC-16/CCITT-FALSE(poly 0x1021, init 0xFFFF) over VER..PAYLOAD.
//   - Every known TYPE has exactly one LEN. A header with an unknown TYPE, or a
//     LEN that doesn't match its TYPE, is rejected as soon as those bytes
//     arrive: line noise costs a few bytes of scanning, not a whole frame.
//   - On any error the receiver drops only the first byte it holds and scans
//     again from the next SOF it already has, so a real frame that started
//     inside a false candidate is still found.
//   - STATUS is a complete snapshot: a lost frame costs only time. Button
//     presses survive lost frames through wrapping press counters, handwheel
//     motion through the cumulative MPG count; the receiver uses differences.
//   - Selector positions are 1-based. 0xFF, and anything outside the
//     selector's 1..positions range, decodes to PANEL_SEL_INVALID: the wire
//     never carries a "default" position.
//   - No packed structs: every field is encoded byte by byte, little-endian,
//     so both compilers and both endiannesses agree.
//
//******************************************************************************

#ifndef PanelProtocol_h
#define PanelProtocol_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// *****************************************************************************
// ***   Wire format   *********************************************************
// *****************************************************************************

#define PANEL_PROTO_SOF         0xA5u
// VER changes only for incompatible changes. A receiver drops every frame with
// another VER and counts it(err_version), so a mismatch shows as "no frames".
#define PANEL_PROTO_VERSION     0x02u // 2: 19 buttons, STATUS 32 bytes
// Revision of this header, reported in HELLO. Compatible changes only, such as
// a new flag bit that old receivers ignore.
#define PANEL_PROTO_REVISION    3u // 2: PANEL_FLAG_SIM, 3: VER 2(pendant buttons P1-P7)

#define PANEL_PROTO_HEADER_SIZE 5u  // SOF, VER, TYPE, SEQ, LEN
#define PANEL_PROTO_CRC_SIZE    2u
#define PANEL_PROTO_OVERHEAD    (PANEL_PROTO_HEADER_SIZE + PANEL_PROTO_CRC_SIZE)
// Upper bound for buffers. LEN is still checked against the TYPE.
#define PANEL_PROTO_MAX_PAYLOAD 32u
#define PANEL_PROTO_MAX_FRAME   (PANEL_PROTO_MAX_PAYLOAD + PANEL_PROTO_OVERHEAD)

// Default line settings: 8 data bits, no parity, 1 stop bit
#define PANEL_PROTO_BAUD        115200u

// I2C transport(pin map P5, docs/PROTOCOL.md section 7). The panel is an I2C
// target that queues the same frames the UART would send. The reader reads
// one block of PANEL_I2C_BLOCK_SIZE bytes at a time: byte 0 is the length of
// the frame that follows(0: no frame waiting), then the frame, then zeros.
// A frame leaves the queue only when it and the byte after it were clocked
// out, so a read cut short delivers it again rather than losing it. The
// reader takes a frame only from a read that completed. When the queue is
// full the oldest frame is dropped: frames never arrive more than a few
// sender intervals late.
#define PANEL_I2C_ADDRESS       0x42u // 7-bit address
#define PANEL_I2C_BLOCK_SIZE    (1u + PANEL_PROTO_MAX_FRAME + 1u)

// Frame types. 0x01-0x7F: PanelMCU -> SmartPendant, 0x80-0xFF: the other way.
#define PANEL_TYPE_STATUS       0x01u // full input snapshot
#define PANEL_TYPE_HELLO        0x02u // firmware identity, at boot and every second
#define PANEL_TYPE_LEDS         0x81u // reserved for SmartPendant -> PanelMCU, not defined yet

#define PANEL_STATUS_LEN        32u
#define PANEL_HELLO_LEN         7u

// Sender timing. STATUS goes out when anything changed, but not sooner than
// MIN after the previous one, and at the latest MAX after it. A 39 byte frame
// takes 3.4 ms at 115200 baud, so the line is never more than 68 % busy.
#define PANEL_STATUS_MIN_INTERVAL_MS 5u
#define PANEL_STATUS_MAX_INTERVAL_MS 20u
#define PANEL_HELLO_INTERVAL_MS      1000u

// *****************************************************************************
// ***   Inputs   **************************************************************
// *****************************************************************************

// Button and switch bits in panel_status_t.buttons and indexes of press_cnt[]
enum
{
  PANEL_BTN_ESTOP = 0,       // B0  E-stop status(NC contact: open = active)
  PANEL_BTN_RESET,           // B1  push
  PANEL_BTN_OPT_STOP,        // B2  toggle
  PANEL_BTN_BLOCK_DELETE,    // B3  toggle
  PANEL_BTN_RAPID,           // B4  push, Manual Rapid Traverse
  PANEL_BTN_JOG_PLUS,        // B5  push
  PANEL_BTN_JOG_MINUS,       // B6  push
  PANEL_BTN_CYCLE_START,     // B7  push
  PANEL_BTN_FEED_HOLD,       // B8  push
  PANEL_BTN_COOLANT,         // B9  toggle
  PANEL_BTN_TOOL_DECLAMP,    // B10 push
  PANEL_BTN_LUBE,            // B11 push, Lubrication Inch
  PANEL_BTN_P1,              // B12 push, pendant button 1(job not assigned yet)
  PANEL_BTN_P2,              // B13 push, pendant button 2
  PANEL_BTN_P3,              // B14 push, pendant button 3
  PANEL_BTN_P4,              // B15 push, pendant button 4
  PANEL_BTN_P5,              // B16 push, pendant button 5
  PANEL_BTN_P6,              // B17 push, pendant button 6
  PANEL_BTN_P7,              // B18 push, pendant button 7
  PANEL_BTN_COUNT
};
#define PANEL_BUTTONS_MASK      0x0007FFFFu // 3 bytes on the wire; bits 19-23 are sent as 0 and ignored
// The pendant buttons P1-P7
#define PANEL_PENDANT_MASK      0x0007F000u

// Selector indexes in panel_status_t.sel[]
enum
{
  PANEL_SEL_AXIS = 0,        // 8 positions
  PANEL_SEL_MODE,            // 8 positions
  PANEL_SEL_FEED,            // 16 positions
  PANEL_SEL_RAPID_STEP,      // 4 positions
  PANEL_SEL_SPINDLE,         // 16 positions
  PANEL_SEL_COUNT
};
#define PANEL_SEL_INVALID       0xFFu

// Status flags. Bits 4-7 are sent as 0 and ignored.
#define PANEL_FLAG_STARTUP      0x01u // inputs still settling after reset: no input is valid yet
#define PANEL_FLAG_INPUT_FAULT  0x02u // the panel found an input it can't trust
#define PANEL_FLAG_WDG_RESET    0x04u // this run of the panel started with a watchdog reset
#define PANEL_FLAG_SIM          0x08u // inputs come from the PANEL_SIM test pattern, not the panel
#define PANEL_FLAGS_MASK        0x0Fu

// HELLO reset cause bits(the RCC reset flags of the panel MCU)
#define PANEL_RESET_POWER       0x01u // power-on or power-down reset
#define PANEL_RESET_PIN         0x02u // NRST pin
#define PANEL_RESET_IWDG        0x04u // independent watchdog
#define PANEL_RESET_WWDG        0x08u // window watchdog
#define PANEL_RESET_SOFTWARE    0x10u
#define PANEL_RESET_BROWNOUT    0x20u
#define PANEL_RESET_LOW_POWER   0x40u

// *****************************************************************************
// ***   Types   ***************************************************************
// *****************************************************************************

// STATUS payload, decoded
typedef struct
{
  uint32_t buttons;                    // bit n = button n active(debounced)
  uint8_t  press_cnt[PANEL_BTN_COUNT]; // rising edges per button, wrapping
  uint8_t  sel[PANEL_SEL_COUNT];       // 1-based position or PANEL_SEL_INVALID
  int32_t  mpg_count;                  // cumulative handwheel count, wrapping
  uint8_t  flags;                      // PANEL_FLAG_*
} panel_status_t;

// HELLO payload, decoded
typedef struct
{
  uint8_t  proto_rev;                  // PANEL_PROTO_REVISION of the sender
  uint8_t  fw_major;
  uint8_t  fw_minor;
  uint8_t  fw_patch;
  uint16_t config_crc;                 // CRC-16 of the panel's pin map, tables and timings
  uint8_t  reset_cause;                // PANEL_RESET_* of this run
} panel_hello_t;

// A frame that passed every check
typedef struct
{
  uint8_t type;
  uint8_t seq;
  uint8_t len;
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
} panel_frame_t;

// Receiver statistics. Every byte put into the receiver ends up in exactly
// one place: a delivered frame, bytes_skipped, overflow, or the buffer.
typedef struct
{
  uint32_t frames_ok;     // frames delivered
  uint32_t err_version;   // SOF followed by another VER
  uint32_t err_header;    // unknown TYPE, or LEN not the one of its TYPE
  uint32_t err_crc;       // complete candidate with a wrong CRC
  uint32_t bytes_skipped; // bytes discarded while looking for a frame start
  uint32_t seq_lost;      // frames missing according to SEQ
  uint32_t overflow;      // bytes refused because the buffer was full
} panel_rx_stats_t;

// Receiver state. Initialize with panel_rx_init().
typedef struct
{
  uint8_t buf[PANEL_PROTO_MAX_FRAME];
  uint8_t count;
  bool have_seq;
  uint8_t last_seq;
  panel_rx_stats_t stats;
} panel_rx_t;

// *****************************************************************************
// ***   Global: CRC-16/CCITT-FALSE, one byte   ********************************
// *****************************************************************************
static inline uint16_t panel_crc16_add(uint16_t crc, uint8_t c)
{
  uint_fast8_t bits = 8u;
  crc ^= (uint16_t)((uint16_t)c << 8);
  do
  {
    bool msb = ((crc & 0x8000u) != 0u);
    crc = (uint16_t)(crc << 1);
    if(msb) crc ^= 0x1021u;
  }
  while(--bits != 0u);
  return crc;
}

// *****************************************************************************
// ***   Global: CRC-16/CCITT-FALSE of a buffer(check value 0x29B1)   *********
// *****************************************************************************
static inline uint16_t panel_crc16(const uint8_t* data, size_t length)
{
  uint16_t crc = 0xFFFFu;
  for(size_t i = 0u; i < length; i++)
  {
    crc = panel_crc16_add(crc, data[i]);
  }
  return crc;
}

// *****************************************************************************
// ***   Global: payload length of a frame type, 0 for an unknown type   ******
// *****************************************************************************
static inline uint8_t panel_payload_len(uint8_t type)
{
  uint8_t len = 0u;
  switch(type)
  {
    case PANEL_TYPE_STATUS:
      len = PANEL_STATUS_LEN;
      break;
    case PANEL_TYPE_HELLO:
      len = PANEL_HELLO_LEN;
      break;
    default:
      len = 0u; // includes PANEL_TYPE_LEDS until it is defined
      break;
  }
  return len;
}

// *****************************************************************************
// ***   Global: number of positions of a selector, 0 for an unknown index   **
// *****************************************************************************
static inline uint8_t panel_sel_positions(uint_fast8_t sel)
{
  uint8_t positions = 0u;
  switch(sel)
  {
    case PANEL_SEL_AXIS:
    case PANEL_SEL_MODE:
      positions = 8u;
      break;
    case PANEL_SEL_FEED:
    case PANEL_SEL_SPINDLE:
      positions = 16u;
      break;
    case PANEL_SEL_RAPID_STEP:
      positions = 4u;
      break;
    default:
      positions = 0u;
      break;
  }
  return positions;
}

// *****************************************************************************
// ***   Global: selector position, or PANEL_SEL_INVALID if out of range   ****
// *****************************************************************************
static inline uint8_t panel_sel_check(uint_fast8_t sel, uint8_t position)
{
  return ((position >= 1u) && (position <= panel_sel_positions(sel))) ? position : (uint8_t)PANEL_SEL_INVALID;
}

// *****************************************************************************
// ***   Global: handwheel counts since an earlier count, wrap-safe   *********
// *****************************************************************************
static inline int32_t panel_mpg_delta(int32_t now, int32_t before)
{
  // Unsigned subtraction wraps without undefined behaviour; the conversion
  // back is modulo 2^32 on every compiler these projects use.
  return (int32_t)((uint32_t)now - (uint32_t)before);
}

// *****************************************************************************
// ***   Global: presses since an earlier press count, wrap-safe   ************
// *****************************************************************************
static inline uint8_t panel_press_delta(uint8_t now, uint8_t before)
{
  return (uint8_t)(now - before);
}

// *****************************************************************************
// ***   Global: write little-endian u16   *************************************
// *****************************************************************************
static inline void panel_put_u16(uint8_t* p, uint16_t v)
{
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)(v >> 8);
}

// *****************************************************************************
// ***   Global: read little-endian u16   **************************************
// *****************************************************************************
static inline uint16_t panel_get_u16(const uint8_t* p)
{
  return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8));
}

// *****************************************************************************
// ***   Global: write little-endian u24(the low 3 bytes of v)   ***************
// *****************************************************************************
static inline void panel_put_u24(uint8_t* p, uint32_t v)
{
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)((v >> 8) & 0xFFu);
  p[2] = (uint8_t)((v >> 16) & 0xFFu);
}

// *****************************************************************************
// ***   Global: read little-endian u24   **************************************
// *****************************************************************************
static inline uint32_t panel_get_u24(const uint8_t* p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

// *****************************************************************************
// ***   Global: write little-endian u32   *************************************
// *****************************************************************************
static inline void panel_put_u32(uint8_t* p, uint32_t v)
{
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)((v >> 8) & 0xFFu);
  p[2] = (uint8_t)((v >> 16) & 0xFFu);
  p[3] = (uint8_t)(v >> 24);
}

// *****************************************************************************
// ***   Global: read little-endian u32   **************************************
// *****************************************************************************
static inline uint32_t panel_get_u32(const uint8_t* p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// *****************************************************************************
// ***   Global: build a frame, returns its size or 0 if not possible   *******
// *****************************************************************************
// Refuses an unknown type, a length that isn't the type's, and a buffer that
// is too small. out_size >= PANEL_PROTO_MAX_FRAME always fits.
static inline size_t panel_frame_build(uint8_t* out, size_t out_size, uint8_t type, uint8_t seq,
                                       const uint8_t* payload, uint8_t len)
{
  size_t size = 0u;
  if((len != 0u) && (len == panel_payload_len(type)) && (out_size >= (size_t)PANEL_PROTO_OVERHEAD + len))
  {
    out[0] = PANEL_PROTO_SOF;
    out[1] = PANEL_PROTO_VERSION;
    out[2] = type;
    out[3] = seq;
    out[4] = len;
    memcpy(&out[PANEL_PROTO_HEADER_SIZE], payload, len);
    panel_put_u16(&out[PANEL_PROTO_HEADER_SIZE + len], panel_crc16(&out[1], (size_t)PANEL_PROTO_HEADER_SIZE - 1u + len));
    size = (size_t)PANEL_PROTO_OVERHEAD + len;
  }
  return size;
}

// *****************************************************************************
// ***   Global: encode a STATUS payload, returns PANEL_STATUS_LEN   **********
// *****************************************************************************
// Out-of-range selector positions are sent as PANEL_SEL_INVALID and reserved
// bits as 0, so the sender can't put a value on the wire that a receiver would
// have to guess about.
static inline uint8_t panel_status_encode(const panel_status_t* s, uint8_t* payload)
{
  panel_put_u24(&payload[0], s->buttons & PANEL_BUTTONS_MASK);
  memcpy(&payload[3], s->press_cnt, PANEL_BTN_COUNT);
  for(uint_fast8_t i = 0u; i < PANEL_SEL_COUNT; i++)
  {
    payload[3u + PANEL_BTN_COUNT + i] = panel_sel_check(i, s->sel[i]);
  }
  panel_put_u32(&payload[27], (uint32_t)s->mpg_count);
  payload[31] = (uint8_t)(s->flags & PANEL_FLAGS_MASK);
  return PANEL_STATUS_LEN;
}

// Layout: buttons(3), press counters, selectors, mpg_count(4), flags(1)
#if defined(__cplusplus)
#define PANEL_STATIC_ASSERT(c, m) static_assert(c, m)
#else
#define PANEL_STATIC_ASSERT(c, m) _Static_assert(c, m)
#endif
PANEL_STATIC_ASSERT(3u + PANEL_BTN_COUNT + PANEL_SEL_COUNT + 4u + 1u == PANEL_STATUS_LEN, "STATUS layout");
PANEL_STATIC_ASSERT(PANEL_STATUS_LEN <= PANEL_PROTO_MAX_PAYLOAD, "STATUS too long");

// *****************************************************************************
// ***   Global: decode a STATUS payload, false if the length is wrong   ******
// *****************************************************************************
static inline bool panel_status_decode(const uint8_t* payload, uint8_t len, panel_status_t* s)
{
  bool ok = (len == PANEL_STATUS_LEN);
  if(ok)
  {
    s->buttons = panel_get_u24(&payload[0]) & PANEL_BUTTONS_MASK;
    memcpy(s->press_cnt, &payload[3], PANEL_BTN_COUNT);
    for(uint_fast8_t i = 0u; i < PANEL_SEL_COUNT; i++)
    {
      s->sel[i] = panel_sel_check(i, payload[3u + PANEL_BTN_COUNT + i]);
    }
    s->mpg_count = (int32_t)panel_get_u32(&payload[27]);
    s->flags = (uint8_t)(payload[31] & PANEL_FLAGS_MASK);
  }
  return ok;
}

// *****************************************************************************
// ***   Global: encode a HELLO payload, returns PANEL_HELLO_LEN   ************
// *****************************************************************************
static inline uint8_t panel_hello_encode(const panel_hello_t* h, uint8_t* payload)
{
  payload[0] = h->proto_rev;
  payload[1] = h->fw_major;
  payload[2] = h->fw_minor;
  payload[3] = h->fw_patch;
  panel_put_u16(&payload[4], h->config_crc);
  payload[6] = h->reset_cause;
  return PANEL_HELLO_LEN;
}

// *****************************************************************************
// ***   Global: decode a HELLO payload, false if the length is wrong   *******
// *****************************************************************************
static inline bool panel_hello_decode(const uint8_t* payload, uint8_t len, panel_hello_t* h)
{
  bool ok = (len == PANEL_HELLO_LEN);
  if(ok)
  {
    h->proto_rev = payload[0];
    h->fw_major = payload[1];
    h->fw_minor = payload[2];
    h->fw_patch = payload[3];
    h->config_crc = panel_get_u16(&payload[4]);
    h->reset_cause = payload[6];
  }
  return ok;
}

// *****************************************************************************
// ***   Global: reset a receiver, statistics included   **********************
// *****************************************************************************
static inline void panel_rx_init(panel_rx_t* rx)
{
  memset(rx, 0, sizeof(*rx));
}

// *****************************************************************************
// ***   Global: add one received byte, false if refused(buffer full)   *******
// *****************************************************************************
// Call panel_rx_get() until it returns false after every panel_rx_put(). Then
// the buffer never fills: an incomplete frame is at most one byte shorter than
// the longest known frame, which is shorter than the buffer.
static inline bool panel_rx_put(panel_rx_t* rx, uint8_t rx_byte)
{
  bool ok = (rx->count < sizeof(rx->buf));
  if(ok)
  {
    rx->buf[rx->count] = rx_byte;
    rx->count++;
  }
  else
  {
    rx->stats.overflow++;
  }
  return ok;
}

// *****************************************************************************
// ***   Private: drop n bytes from the front of the receive buffer   *********
// *****************************************************************************
static inline void panel_rx_drop(panel_rx_t* rx, uint8_t n)
{
  rx->count = (uint8_t)(rx->count - n);
  memmove(rx->buf, &rx->buf[n], rx->count);
}

// *****************************************************************************
// ***   Private: give up the candidate at buf[0], keep the next SOF   ********
// *****************************************************************************
static inline void panel_rx_skip(panel_rx_t* rx)
{
  uint8_t n = 1u;
  while((n < rx->count) && (rx->buf[n] != PANEL_PROTO_SOF))
  {
    n++;
  }
  rx->stats.bytes_skipped += n;
  panel_rx_drop(rx, n);
}

// *****************************************************************************
// ***   Global: take the next complete, valid frame, false if none   *********
// *****************************************************************************
static inline bool panel_rx_get(panel_rx_t* rx, panel_frame_t* frame)
{
  bool found = false;
  while((!found) && (rx->count > 0u))
  {
    uint8_t len;
    size_t size;
    if(rx->buf[0] != PANEL_PROTO_SOF)
    {
      panel_rx_skip(rx);
      continue;
    }
    if(rx->count < 2u) break;
    if(rx->buf[1] != PANEL_PROTO_VERSION)
    {
      rx->stats.err_version++;
      panel_rx_skip(rx);
      continue;
    }
    if(rx->count < 3u) break;
    len = panel_payload_len(rx->buf[2]);
    if(len == 0u)
    {
      rx->stats.err_header++;
      panel_rx_skip(rx);
      continue;
    }
    if(rx->count < PANEL_PROTO_HEADER_SIZE) break;
    if(rx->buf[4] != len)
    {
      rx->stats.err_header++;
      panel_rx_skip(rx);
      continue;
    }
    size = (size_t)PANEL_PROTO_OVERHEAD + len;
    if(rx->count < size) break;
    if(panel_crc16(&rx->buf[1], (size_t)PANEL_PROTO_HEADER_SIZE - 1u + len) !=
       panel_get_u16(&rx->buf[PANEL_PROTO_HEADER_SIZE + len]))
    {
      rx->stats.err_crc++;
      panel_rx_skip(rx);
      continue;
    }
    frame->type = rx->buf[2];
    frame->seq = rx->buf[3];
    frame->len = len;
    memcpy(frame->payload, &rx->buf[PANEL_PROTO_HEADER_SIZE], len);
    if(rx->have_seq)
    {
      rx->stats.seq_lost += (uint8_t)(frame->seq - rx->last_seq - 1u);
    }
    rx->have_seq = true;
    rx->last_seq = frame->seq;
    rx->stats.frames_ok++;
    panel_rx_drop(rx, (uint8_t)size);
    found = true;
  }
  return found;
}

#endif
