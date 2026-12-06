// Front-panel buttons: which input of the second TCA9555 (U22, I2C 0x21) is which button.
//
// Board 75d75fb: every button switches its own U22 input to ground (TCA9555 internal pull-ups), so
// several buttons can be pressed at once (the TM1637 key scan they used before saw only one).
// Which switch does what was changed on 6 Dec 2026 so the front of the case has one row under the display: TALK at the
// left, OFFICE 33 mm right of it (far enough apart not to be pressed by mistake) and LOCKDOWN at the right. Only this
// table changed, not the wiring. The net names are older than this and name other functions; the board's silk
// names the functions below.
//   Caps through the face:
//     P03 PB11 TALK      P15 PB7  OFFICE      P16 PB4  the red LOCKDOWN button (under the clear lid)
//     P05 PB10 QUIET (above TALK; only the office version of the case has a cap over it)
//     P01 PB13 VOL+      P00 PB14 VOL-: the speaker volume, one step a press (kept inside the school's volume limits)
//   Under the cover, no cap and no hole in any version of the case (the cover has to come off):
//     P10 PB2  SETUP     P02 PB1  MODE        P14 PB12 UP        P11 PB5  DOWN
//   Not fitted: P04 PB6 (the old SETUP), P06 PB8, P07 PB9 (extra TALK)
//   P13 RADAR.OUT: the LD2410C's OUT pin on J21 through the 0R link (high = someone there)
//   P12 ETH.RST_EXP (W5500 reset, an output) and P17 ETH.INT_EXP (W5500 INT): not buttons (Pins.h, pins::exp2)
//   (PB3 is the AXP2101 power button, not on U22.)
#pragma once
#include <cstdint>

#include "Hal.h"

namespace board {

constexpr uint8_t kButtonExpanderAddr = 0x21;
constexpr int kRadarOutBit = 11;  // P13
constexpr int kVolUpBit = 1, kVolDownBit = 0;  // P01, P00

struct PinMap {
    int bit;  // 0..15 = P00..P17
    ic::Button button;
};
constexpr PinMap kPanelPins[] = {
    {2, ic::kBtnMode},     // PB1 (under the cover)
    {8, ic::kBtnSetup},    // PB2 (under the cover: SETUP)
    {14, ic::kBtnRed},     // PB4 (front: red LOCKDOWN button)
    {9, ic::kBtnDown},     // PB5 (under the cover)
    {4, ic::kBtnSetup},    // PB6 (not fitted)
    {13, ic::kBtnOffice},  // PB7 (front: OFFICE)
    {6, ic::kBtnTalk},     // PB8 (not fitted)
    {7, ic::kBtnTalk},     // PB9 (not fitted)
    {5, ic::kBtnQuiet},    // PB10 (front of the office case: QUIET)
    {3, ic::kBtnTalk},     // PB11 (front: TALK)
    {12, ic::kBtnUp},      // PB12 (under the cover)
};

// U22 input ports (bit n = Pn, P00..P17; a pressed button reads 0) -> the core's button bits.
inline uint8_t buttonsFromInputs(uint16_t inputs) {
    uint8_t held = 0;
    for (const PinMap& m : kPanelPins)
        if (!(inputs & (1u << m.bit))) held |= uint8_t(1u << m.button);
    return held;
}

// The volume buttons, for IPanel::volumeButtons(): bit 0 = VOL+ held, bit 1 = VOL- held.
inline uint8_t volumeFromInputs(uint16_t inputs) {
    return uint8_t((inputs & (1u << kVolUpBit) ? 0 : 1) | (inputs & (1u << kVolDownBit) ? 0 : 2));
}

}  // namespace board
