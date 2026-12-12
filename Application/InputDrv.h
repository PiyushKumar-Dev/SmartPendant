//******************************************************************************
//  @file InputDrv.h
//  @author Nicolai Shlapunov
//
//  @details DevCore: Input Driver Class, header
//
//  @copyright Copyright (c) 2023, Devtronic & Nicolai Shlapunov
//             All rights reserved.
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//  @section SUPPORT
//
//   Devtronic invests time and resources providing this open source code,
//   please support Devtronic and open-source hardware/software by
//   donations and/or purchasing products from Devtronic.
//
//******************************************************************************

#ifndef InputDrv_h
#define InputDrv_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "DevCore.h"

// *****************************************************************************
// * Input Driver Class. This class implement work with user input elements like 
// * buttons and encoders.
class InputDrv : public AppTask
{
  public:
    // *************************************************************************
    // ***   Enum with all buttons   *******************************************
    // *************************************************************************
    typedef enum : uint8_t
    {
      BTN_LEFT = 0u,  // Face Left button
      BTN_RIGHT,      // Face Right button
      BTN_LEFT_UP,    // Side Left Up button
      BTN_LEFT_DOWN,  // Side Left Down button
      BTN_RIGHT_UP,   // Side Right Up button
      BTN_RIGHT_DOWN, // Side Right Down button
      BTN_USR,        // Key button on BlackPill
      BTN_MAX         // Buttons count
    } ButtonType;

    // ***   Enum with masks for all buttons   *********************************
    typedef enum : uint8_t
    {
      BTNM_EMPTY = 0u,
      BTNM_LEFT =       (1u << BTN_LEFT),       // Face Left button
      BTNM_RIGHT =      (1u << BTN_RIGHT),      // Face Right button
      BTNM_LEFT_UP =    (1u << BTN_LEFT_UP),    // Side Left Up button
      BTNM_LEFT_DOWN =  (1u << BTN_LEFT_DOWN),  // Side Left Down button
      BTNM_RIGHT_UP =   (1u << BTN_RIGHT_UP),   // Side Right Up button
      BTNM_RIGHT_DOWN = (1u << BTN_RIGHT_DOWN), // Side Right Down button
      BTNM_USR =        (1u << BTN_USR),        // Key button on BlackPill
    } ButtonMaskType;
    // All buttons mask
    static constexpr uint8_t BTNM_ALL = (BTNM_LEFT | BTNM_RIGHT | BTNM_LEFT_UP | BTNM_LEFT_DOWN | BTNM_RIGHT_UP | BTNM_RIGHT_DOWN | BTNM_USR);

    // *************************************************************************
    // ***   Structure to describe callback   **********************************
    // *************************************************************************
    typedef struct CallbackListEntryStruct
    {
      private:
        AppTask* callback_task = nullptr;
        CallbackPtr callback = nullptr;
        void* obj_ptr = nullptr;
        uint8_t mask = 0u; // Mask for button callback list to handle particular button
        struct CallbackListEntryStruct* next = nullptr;
        struct CallbackListEntryStruct* prev = nullptr;
        // InputDrv is friend of structure for access to pointers
        friend class InputDrv;
    } CallbackListEntry;

    // *************************************************************************
    // ***   Button structure for callback   ***********************************
    // *************************************************************************
    typedef struct
    {
      ButtonType btn;
      bool state;
    } ButtonCallbackData;

    // *************************************************************************
    // ***   Get Instance   ****************************************************
    // *************************************************************************
    // * This class is singleton. For use this class you must call GetInstance()
    // * to receive reference to Input Driver class
    static InputDrv& GetInstance(void);

    // *************************************************************************
    // ***   Public: Init Input Driver Task   **********************************
    // *************************************************************************
    // * The pendant's own handwheel isn't read(one handwheel, on the panel):
    // * the encoder clicks come from SetKnobCount().
    Result InitTask(void);

    // *************************************************************************
    // ***   Input Driver Setup   **********************************************
    // *************************************************************************
    virtual Result Setup();

    // *************************************************************************
    // ***   Input Driver Loop   ***********************************************
    // *************************************************************************
    // * If FreeRTOS task used, this function just call ProcessInput() with 1 ms
    // * period. If FreeRTOS tick is 1 ms - this task must have highest priority 
    virtual Result Loop();

    // *************************************************************************
    // ***   Public: Add Buttons Callback handler   ****************************
    // *************************************************************************
    void AddButtonsCallbackHandler(AppTask* callback_task, CallbackPtr callback, void* obj_ptr, uint8_t mask, CallbackListEntry& cble);

    // *************************************************************************
    // ***   Public: Delete Buttons Callback handler   *************************
    // *************************************************************************
    void DeleteButtonsCallbackHandler(CallbackListEntry& cble);

    // *************************************************************************
    // ***   Public: Add Encoder Callback handler   ****************************
    // *************************************************************************
    void AddEncoderCallbackHandler(AppTask* callback_task, CallbackPtr callback, void* obj_ptr, CallbackListEntry& cble);

    // *************************************************************************
    // ***   Public: Delete Encoder Callback handler   *************************
    // *************************************************************************
    void DeleteEncoderCallbackHandler(CallbackListEntry& cble);

    // *************************************************************************
    // ***   Get button current state   ****************************************
    // *************************************************************************
    bool GetButtonCurrentState(ButtonType button);

    // *************************************************************************
    // ***   Get button state   ************************************************
    // *************************************************************************
    // Return button state: true - pressed, false - unpressed
    bool GetButtonState(ButtonType button);

    // *************************************************************************
    // ***   Get button state   ************************************************
    // *************************************************************************
    // Return button state change flag: true - changed, false - not changed
    bool GetButtonState(ButtonType button, bool& btn_state);

    // *************************************************************************
    // ***   Get encoder counts from last call   *******************************
    // *************************************************************************
    // * Return state of encoder. Class counts encoder clicks and stored inside.
    // * This function substract from current encoder counter last_enc_val and
    // * return it to user. Before return last_enc_val will be assigned to
    // * current encoder counter.
    int32_t GetEncoderState(int32_t& last_enc_val);

    // *************************************************************************
    // ***   Get Encoder speed   ***********************************************
    // *************************************************************************
    uint32_t GetEncoderSpeed() {return enc_speed;}

    // *************************************************************************
    // ***   Public: SetKnobCount - clicks of the panel handwheel as a knob   **
    // *************************************************************************
    // * Cumulative, wrapping count of whole detents(PanelCtrl::GetKnobCount()),
    // * set by the PanelLink task. It counts only while the panel Mode selector
    // * isn't MPG, so the knob never moves the machine and MPG jog never
    // * changes a value on the screen.
    inline void SetKnobCount(int32_t cnt) {knob_count = cnt;}

    // **************************************************************************
    // ***   Public: SetWheelMotion - clicks passed to a claiming screen   ******
    // **************************************************************************
    // * Cumulative, wrapping count(PanelCtrl::GetWheelMotionCount()) and
    // * whether the wheel is passed now(PanelCtrl::IsWheelPassed()), set by
    // * the PanelLink task. These clicks don't go to the encoder callbacks.
    void SetWheelMotion(int32_t cnt, bool passed) {wheel_count = cnt; wheel_passed = passed;}

    // **************************************************************************
    // ***   Public: ClaimWheel - a screen wants to move the machine with it   **
    // **************************************************************************
    // * Set by a screen whose wheel moves an axis(jog screen with an axis
    // * picked, rotary table Z/radius/arc) while it wants the wheel, cleared
    // * in its Hide(). The panel passes the wheel only in its MPG mode.
    inline void ClaimWheel(bool claim) {wheel_claim = claim;}

    // **************************************************************************
    // ***   Public: IsWheelClaimed - for the PanelLink task   ******************
    // **************************************************************************
    inline bool IsWheelClaimed(void) const {return wheel_claim;}

    // **************************************************************************
    // ***   Public: IsWheelPassed - the claiming screen gets the clicks now   **
    // **************************************************************************
    inline bool IsWheelPassed(void) const {return wheel_passed;}

    // **************************************************************************
    // ***   Public: GetWheelMotion - clicks passed to the screen since last   **
    // **************************************************************************
    // * last: the caller's copy of the count. Returns 0 while the wheel isn't
    // * passed and then only moves last on, so clicks never wait for later.
    int32_t GetWheelMotion(int32_t& last);

  private:
    // How many cycles button must change state before state will be changed in
    // result returned by GetButtonState() function. For reduce debouncing
    const static uint32_t BUTTON_READ_DELAY = 8u;

    // Knob clicks from the panel handwheel. Written by the PanelLink task and
    // read by this one without a lock: an aligned 32-bit word loads and stores
    // atomically on this core.
    volatile int32_t knob_count = 0;
    // Clicks passed to a screen that claims the wheel(PanelLink task writes)
    volatile int32_t wheel_count = 0;
    volatile bool wheel_passed = false;
    // A screen claims the wheel(Application task writes)
    volatile bool wheel_claim = false;
    // Last wheel motion count seen by the speed calculation
    int32_t last_wheel_value = 0;

    // Button handlers
    CallbackListEntry* btn_callback_list = nullptr;
    // Encoder handlers
    CallbackListEntry* enc_callback_list = nullptr;

    // Mutex for synchronization of callback lists add/remove(same approach
    // as in DevCore ButtonDrv)
    RtosMutex mutex;

    // Ticks variable
    uint32_t last_wake_ticks = 0u;

    // Last button states for GetButtonState() function. Can be called only from one place!
    bool buttons_last_state[BTN_MAX] = {0};

    // Last value for reduce overhead in user task
    int32_t last_enc_value = 0;
    uint32_t last_enc_ms = 0u;
    uint32_t enc_speed = 0u;

    // *************************************************************************
    // ***   Structure to describe button   ************************************
    // *************************************************************************
    typedef struct
    {
      GPIO_TypeDef* button_port;// Button port
      uint16_t button_pin;      // Button pin
      GPIO_PinState pin_state;  // High/low on input treated as pressed
      uint8_t btn_state_cnt;    // Counter for reduce debouncing
      bool btn_state;           // Button state returned by GetButtonState() function
      bool btn_state_tmp;       // Temporary button state for reduce debouncing
    } ButtonProfile;

    // ***   Structures array for describe buttons inputs  *********************
    ButtonProfile buttons[BTN_MAX] =
    {
      {BTN_LEFT_GPIO_Port,  BTN_LEFT_Pin,  GPIO_PIN_RESET, 0, false, false},
      {BTN_RIGHT_GPIO_Port, BTN_RIGHT_Pin, GPIO_PIN_RESET, 0, false, false},
      {BTN_LU_GPIO_Port,    BTN_LU_Pin,    GPIO_PIN_RESET, 0, false, false},
      {BTN_LD_GPIO_Port,    BTN_LD_Pin,    GPIO_PIN_RESET, 0, false, false},
      {BTN_RU_GPIO_Port,    BTN_RU_Pin,    GPIO_PIN_RESET, 0, false, false},
      {BTN_RD_GPIO_Port,    BTN_RD_Pin,    GPIO_PIN_RESET, 0, false, false},
      {BTN_USR_GPIO_Port,   BTN_USR_Pin,   GPIO_PIN_RESET, 0, false, false}
    };

    // *************************************************************************
    // ***   Button data for callback   ****************************************
    // *************************************************************************
    static ButtonCallbackData btn_callback_data[BTN_MAX][2u];

    // *************************************************************************
    // ***   Process Button Input function   ***********************************
    // *************************************************************************
    bool ProcessButtonInput(ButtonProfile& button);

    // *************************************************************************
    // ** Private constructor. Only GetInstance() allow to access this class. **
    // *************************************************************************
    InputDrv() : AppTask(INPUT_DRV_TASK_STACK_SIZE, INPUT_DRV_TASK_PRIORITY, "InputDrv") {};
};

#endif
