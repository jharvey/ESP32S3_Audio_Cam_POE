// Front-panel buttons: which input of the second TCA9555 (U22, I2C 0x21) is which button.
//
// Board 75d75fb: every button switches its own U22 input to ground (TCA9555 internal pull-ups), so
// several buttons can be pressed at once (the TM1637 key scan they used before saw only one).
// Pins re-assigned 2026-12-04 for the present placement (fewest crossing ratsnest lines). The net names are older than
// the case: net /BTN.DOWN is PB5 (the OFFICE cap) and net /BTN.OFFICE is PB7 (DOWN).
//   P02 PB1 TALK   P10 PB2 MODE   P16 PB4 UP   P04 PB6 hidden SETUP (not fitted)
//   P11 PB5 OFFICE: the case's OFFICE cap sits over PB5, the right end of the row under the display
//   P15 PB7 DOWN: bottom of the left column, under the cover
//   P14 PB12 the red LOCKDOWN button (under the clear lid)
//   P05 PB10 QUIET: top of the left column; only the office version of the case has a cap over it
//   P06 PB8  P07 PB9 (not fitted)  P03 PB11: more TALK buttons, any one talks
//   P13 RADAR.OUT: the LD2410C's OUT pin on J21 through the 0R link (high = someone there)
//   P12 LORA_IRQ: the RFM95's DIO0
//   P01 PB13 VOL+   P00 PB14 VOL-: the speaker volume, one step a press (kept inside the school's volume limits)
//   P17 free.  (PB3 is the AXP2101 power button, not on U22.)
#pragma once
#include <cstdint>

#include "Hal.h"

namespace board {

constexpr uint8_t kButtonExpanderAddr = 0x21;
constexpr int kRadarOutBit = 11;  // P13
constexpr int kVolUpBit = 1, kVolDownBit = 0;  // P01, P00
constexpr int kLoraIrqBit = 10;   // P12 (not read yet: the LoRa driver in main.cpp polls the radio over SPI instead)

struct PinMap {
    int bit;  // 0..15 = P00..P17
    ic::Button button;
};
constexpr PinMap kPanelPins[] = {
    {2, ic::kBtnTalk},    // PB1
    {8, ic::kBtnMode},    // PB2
    {14, ic::kBtnUp},     // PB4
    {9, ic::kBtnOffice},  // PB5 (front: OFFICE)
    {4, ic::kBtnSetup},   // PB6 (hidden, not fitted)
    {13, ic::kBtnDown},   // PB7
    {6, ic::kBtnTalk},    // PB8 (not fitted)
    {7, ic::kBtnTalk},    // PB9 (not fitted)
    {5, ic::kBtnQuiet},   // PB10 (front of the office case: QUIET)
    {3, ic::kBtnTalk},    // PB11
    {12, ic::kBtnRed},    // PB12 (front: red LOCKDOWN button)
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
