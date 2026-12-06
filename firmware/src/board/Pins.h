// ESP32-S3 (U7) pin map, taken from the schematic netlist after the 2026-11-22 pin remap
// (pins re-assigned to untangle the ratsnest for the single-sided layout), and the 2026-11-24 camera remap:
// the camera's fast lines (D0-D7, PCLK, XCLK) moved to U7's left and bottom edges, nearest the FPC, so they
// reach it on the top layer without crossing USB (pins 25/26). Then SD and Ethernet moved to the right edge
// (pins 6-11, GPIO1-6): their lines leave the bottom-right corner and pass under the camera bundle to the SD
// card and W5500 (lower left) without crossing it. 2026-12-04: the non-camera GPIOs were shuffled again for the
// present placement (fewest crossing ratsnest lines; the camera pins were left alone), and U20/U21/U22 likewise.
// Regenerate this if the schematic changes.
#pragma once

namespace pins {

constexpr int RGB_LED_GPIO = 0;  // D9 WS2812B data on GPIO0 via R110 33R (CHIP_BOOT strap: driven only after
                                 // boot; R109 10k pull-up holds it high at reset; C71 debounce cap not fitted)

// I2C bus: PCA9685 0x40 (U20), TCA9555 0x20 (U21), AXP2101 0x34 (U18)
constexpr int I2C_SCL = 43;
constexpr int I2C_SDA = 16;  // XTAL_32K_N (no 32 kHz crystal fitted)

// Shared SPI: W5500 Ethernet (U9) and RFM95 LoRa (U19)
constexpr int SPI_MOSI = 7;     // GPIO matrix
constexpr int SPI_MISO = 5;    // U7 pin 10, beside SCLK (pin 11) and MOSI (pin 12)
constexpr int SPI_SCLK = 6;
constexpr int ETH_CS = 12;
constexpr int LORA_CS = 13;
constexpr int RADAR_RX = 1;   // U7 pin 6. /RADAR.TX: the mmWave people sensor's data line (J21 LD2410C or J22 LD2450), 256000 baud
// LoRa DIO0 (LORA_IRQ) is on U21 P14 (exp::LORA_IRQ), and the LD2410C's OUT pin is on U22 P13 (board/Panel.h): both are
// read through an expander

// PDM microphones U16/U17 (L/R by JP7/JP8) on I2S0
constexpr int MIC_CLK = 11;
constexpr int MIC_DATA = 8;   // net /ESP.MIC.SD

// Speaker amp MAX98357A (U15) on I2S1
constexpr int SPK_BCLK = 14;  // net /ESP.MIC.SCK
constexpr int SPK_WS = 9;     // net /ESP.I2S.WS
constexpr int SPK_DOUT = 10;  // net /SPK.DIN

// SD card, SDMMC 1-bit (DAT3 pulled up by R29, not on a GPIO)
// Order on U7 (pins 9, 8, 7) matches the card's CMD, CLK, D0 (remapped 2026-12-05 so the tracks do not cross).
constexpr int SD_CMD = 4;    // net /SD.MOSI
constexpr int SD_CLK = 3;    // GPIO3 is the JTAG-source strap, ignored unless its eFuse is burned (R31 pulls CLK up)
constexpr int SD_D0 = 2;     // net /SD.MISO

// Camera (OV2640 / OV5640). No PWDN/RESET GPIOs; power via TCA9555 U21 P01 (exp::CAM_PWR).
constexpr int CAM_XCLK = 45;  // net /CAM.MCLK, U7 pin 51. Strapping pin, but only the ESP32 drives it
constexpr int CAM_SIOD = 15;  // CAM.SDA
constexpr int CAM_SIOC = 17;  // CAM.SCL
constexpr int CAM_VSYNC = 18;
constexpr int CAM_HREF = 21;
constexpr int CAM_PCLK = 41;  // U7 pin 47
constexpr int CAM_D0 = 39, CAM_D1 = 47, CAM_D2 = 48, CAM_D3 = 38;  // pins 44, 37 (SPICLK_P), 36 (SPICLK_N), 43
constexpr int CAM_D4 = 40, CAM_D5 = 42, CAM_D6 = 44, CAM_D7 = 46;  // pins 45, 48, 50 (U0RXD), 52 (strapping)
// GPIO45 (VDD_SPI voltage strap) carries XCLK, an ESP32 output: the camera can't hold it high at reset.
// GPIO46 carries D7, a camera output. GPIO46 only matters with GPIO0 low (download mode): GPIO0 = 0 and
// GPIO46 = 1 is not a valid boot mode. At power-up the camera is off (U21's pins are inputs at reset, R14
// holds Q1 off), so this only bites if the camera is powered when BOOT is held. Keep it that way: power the camera off (CAM_PWR high) before
// any restart. Normal SPI boot (GPIO0 high) ignores GPIO46.
// GPIO3 (SD.CLK, pulled up by R31) is the JTAG-source strap; it is ignored unless the STRAP_JTAG_SEL eFuse is burned.

// TCA9555 (U21) bits, 0..15 = P00..P17. Outputs and inputs are on both ports (2026-12-04 remap).
namespace exp {
constexpr int LORA_RST = 0;    // P00
constexpr int CAM_PWR = 1;     // P01  camera power (Q1 via R15)
constexpr int TM_DIO = 2;      // P02  TM1637 DIO
constexpr int TM_CLK = 3;      // P03  TM1637 CLK (display + key scan)
constexpr int PWM_OE = 8;      // P10  PCA9685 /OE, high = outputs LOW = every output switch off
constexpr int PMU_IRQ = 10;    // P12  AXP2101 IRQ, input
constexpr int LORA_IRQ = 12;   // P14  RFM95 DIO0, input (not read yet: the LoRa driver polls the radio over SPI)
// The output switches' fault flags (SY6288 OCB, open-drain, low = over-current / thermal shutdown; TCA9555
// internal pull-ups): inputs.
constexpr int FLT_RC = 4, FLT_IR = 5, FLT_OTH = 6, FLT_WH = 7;  // P04..P07
constexpr int FLT_M1 = 9, FLT_M3 = 14, FLT_M2 = 15;             // P11, P16, P17
constexpr int P13_SPARE = 11, P15_SPARE = 13;                    // P13, P15 (2026-12-05: the W5500 lines moved to U22)
// Inputs: everything that is not driven. Bits not listed here or in kOutputs stay inputs.
constexpr unsigned kOutputs = 1u << LORA_RST | 1u << CAM_PWR | 1u << PWM_OE;
}  // namespace exp

// The W5500's two expander lines are on the button expander U22 (0x21), next to the Ethernet corner of the board.
// Every other U22 pin is a button input (board/Panel.h).
namespace exp2 {
constexpr int ETH_RST = 10;    // P12  W5500 reset (via R27), the only U22 output. Input with pull-up at power-up = not in reset
constexpr int ETH_INT = 15;    // P17  W5500 INT, input (W5500 runs polled)
// (swapped 2026-12-05 so the two lines reach R26/R27 without crossing)
}  // namespace exp2

// PCA9685 (U20) channels, push-pull (MODE2.OUTDRV = 1). Output switches are SY6288 (EN high = on, 100k
// pull-down: off at power-up, when U20 is unpowered and while /OE is high).
namespace pwm {
constexpr int RC_PWR = 1;                                          // servo 5 V switch (Q2), high = on
constexpr int RC_PAN = 2, RC_TILT = 4, RC_ROT = 5, RC_OTHER = 8;  // servo signals, 4.7k pull-ups
constexpr int LED_WHITE = 9, LED_IR = 10, LED_OTHER = 13;           // lamp switches Q3 Q4 Q5, high = on
constexpr int MISC1 = 14, MISC2 = 0, MISC3 = 15;                   // MISC.OUT switches Q6-Q8 (laser on one of these)
constexpr int EXP11 = 7, EXP12 = 6, EXP13 = 12, EXP14 = 3, EXP15 = 11;  // spare outputs on the expansion header
}  // namespace pwm

}  // namespace pins
