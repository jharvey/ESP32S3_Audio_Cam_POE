// ESP32-S3 entry point: board drivers behind the core's HAL interfaces.
//
// STATUS: compiles (Arduino-ESP32 3.2, see platformio.ini), not yet run on a board. The core
// in src/core is tested in the PC simulator; the drivers here are marked TODO where hardware
// behaviour still has to be confirmed on a real board.
#include <Arduino.h>
#include <ESP_I2S.h>
#include <ETH.h>
#include <NetworkUdp.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <SD_MMC.h>
#include <Update.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Wire.h>

#include <atomic>
#include <functional>

#include <driver/spi_master.h>
#include <esp_camera.h>
#include <esp_heap_caps.h>

#include "core/rns/RnsCrypto.h"
#include <esp_netif.h>
#include <lwip/sockets.h>
#include <net/if.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <soc/rtc_cntl_reg.h>

#include "Intercom.h"
#include "NlmsAec.h"
#include "WebUi.h"
#include "board/EspSrAec.h"
#include "board/Panel.h"
#include "board/Pins.h"
#include "board/Tm1637.h"

namespace {

// ---- I2C chips ---------------------------------------------------------------------
constexpr uint8_t kTca9555 = 0x20;
constexpr uint8_t kPca9685 = 0x40;
constexpr uint8_t kAxp2101 = 0x34;

// One lock for the I2C bus: the panel task, the audio task (self-test) and setup all use it.
SemaphoreHandle_t gI2c;
struct I2cLock {
    I2cLock() { xSemaphoreTakeRecursive(gI2c, portMAX_DELAY); }
    ~I2cLock() { xSemaphoreGiveRecursive(gI2c); }
};

bool i2cPresent(uint8_t addr) {
    I2cLock lock;
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void i2cWrite(uint8_t addr, uint8_t reg, uint8_t v) {
    I2cLock lock;
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(v);
    Wire.endTransmission();
}

uint8_t i2cRead(uint8_t addr, uint8_t reg, bool* ok) {
    I2cLock lock;
    Wire.beginTransmission(addr);
    Wire.write(reg);
    *ok = Wire.endTransmission(false) == 0 && Wire.requestFrom(addr, uint8_t(1)) == 1;
    return *ok ? uint8_t(Wire.read()) : 0;
}

// AXP2101 power manager. Register use from the datasheet; to confirm on the first board.
//   0x00 status 1: bit 5 = VBUS good (PoE or USB power present), bit 3 = battery present
//   0x18 bit 3 = fuel gauge on;  0xA4 = battery percent (fuel gauge)
class Pmu {
public:
    void begin() {
        bool ok;
        uint8_t v = i2cRead(kAxp2101, 0x18, &ok);
        if (ok) i2cWrite(kAxp2101, 0x18, uint8_t(v | 0x08));
        ok_ = ok;
    }
    ic::PowerState read() {
        ic::PowerState s;
        bool ok;
        uint8_t st = i2cRead(kAxp2101, 0x00, &ok);
        if (!ok) return s;  // no answer: report PoE, no battery (the safe default)
        s.source = (st & 0x20) ? ic::PowerSource::PoE : ic::PowerSource::Battery;
        s.hasBattery = st & 0x08;
        if (s.hasBattery) {
            uint8_t pct = i2cRead(kAxp2101, 0xA4, &ok);
            s.batteryPct = ok ? std::min<uint8_t>(pct, 100) : 0;
        }
        return s;
    }
    bool ok() const { return ok_; }

private:
    bool ok_ = false;
};
Pmu gPmu;

// U21: 16 bits, P00..P17 = bits 0..15. Outputs and inputs sit on both ports (Pins.h).
class Expander {
public:
    void begin() {
        I2cLock lock;
        out_ = 0;  // TM1637 CLK/DIO output latches stay 0: they are driven open-drain via cfg_
        out_ |= 1u << pins::exp::LORA_RST;
        out_ |= 1u << pins::exp::PWM_OE;   // /OE high: PCA9685 outputs LOW (MODE2 OUTNE = 00) = all switches off
        out_ |= 1u << pins::exp::CAM_PWR;  // high = Q1 (P-FET) off = camera unpowered
        write();
        // Directions: 1 = input. Everything but the three outputs is an input; the TM1637 lines start
        // released (input, pulled up by R38/R39).
        cfg_ = uint16_t(~pins::exp::kOutputs);
        writeCfg();
    }
    void set(int bit, bool on) {
        I2cLock lock;
        if (on) out_ = uint16_t(out_ | (1u << bit));
        else out_ = uint16_t(out_ & ~(1u << bit));
        write();
    }
    // Open-drain line: high = release (input), low = drive the 0 in the output latch.
    void openDrain(int bit, bool high) {
        uint16_t c = high ? uint16_t(cfg_ | (1u << bit)) : uint16_t(cfg_ & ~(1u << bit));
        if (c == cfg_) return;
        cfg_ = c;
        writeCfg();
    }
    // Both input ports (bit n = Pn). 0xFFFF if the read fails.
    uint16_t inputs() {
        I2cLock lock;
        return readInputs();
    }
    bool input(int bit) { return (readInputs() >> bit) & 1; }

private:
    uint16_t readInputs() {
        Wire.beginTransmission(kTca9555);
        Wire.write(0);  // input port 0, then port 1
        Wire.endTransmission(false);
        if (Wire.requestFrom(kTca9555, uint8_t(2)) != 2) return 0xffff;
        uint16_t v = uint16_t(Wire.read());
        return uint16_t(v | uint16_t(Wire.read()) << 8);
    }
    void write() {
        i2cWrite(kTca9555, 2, uint8_t(out_));
        i2cWrite(kTca9555, 3, uint8_t(out_ >> 8));
    }
    void writeCfg() {
        i2cWrite(kTca9555, 6, uint8_t(cfg_));
        i2cWrite(kTca9555, 7, uint8_t(cfg_ >> 8));
    }
    uint16_t out_ = 0, cfg_ = 0xffff;
};

class Pwm {
public:
    // The output switches (SY6288) turn on when U20 drives their EN high. The PCA9685 powers up with
    // every output LOW (datasheet 7.5), /OE high also drives them LOW (OUTNE = 00), and each EN has a
    // 100k pull-down, so everything is off from power-up without firmware. safeOff() restates that
    // first thing at boot (all channels full off, push-pull) in case U20 kept state through an ESP32 reset.
    void safeOff() {
        i2cWrite(kPca9685, 0xFD, 0x10);  // ALL_LED_OFF_H: full off on every channel (the reset value)
        i2cWrite(kPca9685, 0x01, 0x04);  // MODE2: OUTDRV = 1 push-pull, INVRT = 0, OUTNE = 00
        on_ = tripped_ = 0;
    }
    void begin() {
        safeOff();
        i2cWrite(kPca9685, 0x00, 0x10);  // MODE1: sleep (prescale can only be set asleep)
        i2cWrite(kPca9685, 0xFE, 121);   // 25 MHz / (4096 * 50 Hz) - 1
        i2cWrite(kPca9685, 0x01, 0x04);  // MODE2: push-pull, /OE high = all LOW (off)
        i2cWrite(kPca9685, 0x00, 0x20);  // MODE1: awake, auto-increment
        delay(1);
        // LOW = switches off: servo power, lamps and MISC outputs.
        for (int ch : {pins::pwm::RC_PWR, pins::pwm::LED_WHITE, pins::pwm::LED_IR, pins::pwm::LED_OTHER,
                       pins::pwm::MISC1, pins::pwm::MISC2, pins::pwm::MISC3})
            fullOff(ch);
    }
    // Push-pull: "full on" drives the pin high (switch on), "full off" drives it low.
    // A channel whose switch reported a fault stays off until it is switched off and on again.
    void fullOn(int ch) {
        if (tripped_ & (1u << ch)) return;
        on_ |= uint16_t(1u << ch);
        reg(ch, 0x1000, 0x0000);
    }
    void fullOff(int ch) {
        on_ &= uint16_t(~(1u << ch));
        tripped_ &= uint16_t(~(1u << ch));
        reg(ch, 0x0000, 0x1000);
    }
    bool isOn(int ch) const { return on_ & (1u << ch); }
    // Over-current / thermal fault on an output that is on: switch it off and keep it off.
    void trip(int ch) {
        reg(ch, 0x0000, 0x1000);
        on_ &= uint16_t(~(1u << ch));
        tripped_ |= uint16_t(1u << ch);
    }
    uint16_t tripped() const { return tripped_; }
    void servoUs(int ch, int us) { reg(ch, 0, uint16_t(us * 4096L / 20000)); }  // 50 Hz frame

private:
    void reg(int ch, uint16_t on, uint16_t off) {
        I2cLock lock;
        Wire.beginTransmission(kPca9685);
        Wire.write(uint8_t(0x06 + 4 * ch));
        Wire.write(uint8_t(on));
        Wire.write(uint8_t(on >> 8));
        Wire.write(uint8_t(off));
        Wire.write(uint8_t(off >> 8));
        Wire.endTransmission();
    }
    volatile uint16_t on_ = 0, tripped_ = 0;
};

Expander gExp;
Pwm gPwm;

// ---- front panel: TM1637 through the expander, in its own low-priority task -----------
class ExpanderLines : public board::Tm1637Lines {
public:
    void clk(bool high) override { gExp.openDrain(pins::exp::TM_CLK, high); }
    void dio(bool high) override { gExp.openDrain(pins::exp::TM_DIO, high); }
    bool readDio() override { return gExp.input(pins::exp::TM_DIO); }
};
ExpanderLines gTmLines;
board::Tm1637 gTm(gTmLines);
std::atomic<uint8_t> gButtons{0};
std::atomic<uint8_t> gVolButtons{0};  // VOL+ / VOL- (U22 P01, P00)
std::atomic<uint8_t> gRadarOut{2};  // the people sensor's OUT pin (U22 P13): 0 low, 1 high, 2 not read
std::atomic<uint32_t> gDisplay{0x00202020};  // 3 chars + dots, written by the audio task
std::atomic<bool> gDisplayOk{false};
std::atomic<uint32_t> gShutter{0};  // camera shutter from the core: pulse width in microseconds, bit 16 = slow; 0 = nothing asked yet
std::atomic<uint8_t> gLamps[3];  // lamp levels from the core (audio task), applied by the panel task
std::atomic<uint32_t> gRgb{0};     // RGB LED colour 0xRRGGBB, applied by the panel task
std::atomic<bool> gButtonsOk{false};

// Output switch faults: each SY6288 pulls its OCB line low on over-current or thermal shutdown
// (shorted lamp cable, stalled servos). The switch already limits the current; firmware then turns
// that output off so a short can't keep loading the 5 V rail, and says so.
struct OutputFault {
    int ch, bit;
    const char* name;
};
const OutputFault kOutputs[] = {
    {pins::pwm::LED_WHITE, pins::exp::FLT_WH, "white lamp (J13)"}, {pins::pwm::LED_IR, pins::exp::FLT_IR, "IR lamp (J12)"},
    {pins::pwm::LED_OTHER, pins::exp::FLT_OTH, "call light (J11)"}, {pins::pwm::MISC1, pins::exp::FLT_M1, "MISC1 (J17)"},
    {pins::pwm::MISC2, pins::exp::FLT_M2, "MISC2 (J18)"},          {pins::pwm::MISC3, pins::exp::FLT_M3, "MISC3 (J19)"},
    {pins::pwm::RC_PWR, pins::exp::FLT_RC, "servo power"},
};
std::atomic<uint16_t> gOutputFaults{0};  // bit = PCA9685 channel tripped since boot (for the self-test)

uint16_t faultMask() {
    uint16_t m = 0;
    for (const OutputFault& o : kOutputs) m = uint16_t(m | (1u << o.bit));
    return m;
}

void checkOutputFaults() {
    static uint8_t seen[8] = {0};
    static const uint16_t mask = faultMask();
    uint16_t in = gExp.inputs();
    if ((in & mask) == mask) {  // read failed (0xFFFF) or no fault anywhere
        for (auto& s : seen) s = 0;
        return;
    }
    for (size_t i = 0; i < sizeof(kOutputs) / sizeof(kOutputs[0]); i++) {
        const OutputFault& o = kOutputs[i];
        bool fault = !(in & (1u << o.bit));
        // Soft-start into a capacitive load can flag briefly: act on two scans in a row (~60 ms).
        seen[i] = (fault && gPwm.isOn(o.ch)) ? uint8_t(seen[i] + 1) : 0;
        if (seen[i] == 2) {
            gPwm.trip(o.ch);
            gOutputFaults = uint16_t(gOutputFaults.load() | (1u << o.ch));
            Serial.printf("OUTPUT FAULT: %s over-current or overheated, switched off\n", o.name);
        }
    }
}

// W5500 reset on U22 P12 (port 1, bit 2): high = run. Sets the latch first, then makes P12 an output, so the line
// never glitches low; the other U22 pins stay inputs (config register 7 bit = 1).
void ethReset(bool run) {
    I2cLock lock;
    const int b = pins::exp2::ETH_RST - 8;
    i2cWrite(board::kButtonExpanderAddr, 3, run ? uint8_t(0xff) : uint8_t(~(1u << b)));
    i2cWrite(board::kButtonExpanderAddr, 7, uint8_t(~(1u << b)));
}

void panelTask(void*) {
    uint32_t shown = 0xffffffff;
    for (;;) {
        checkOutputFaults();
        {
            I2cLock lock;
            // Buttons: U22 input ports 0 and 1 in one read (pressed = 0).
            Wire.beginTransmission(board::kButtonExpanderAddr);
            Wire.write(0);
            Wire.endTransmission(false);
            if (Wire.requestFrom(board::kButtonExpanderAddr, uint8_t(2)) == 2) {
                uint16_t in = uint16_t(Wire.read());
                in = uint16_t(in | uint16_t(Wire.read()) << 8);
                gButtons = board::buttonsFromInputs(in);
                gVolButtons = board::volumeFromInputs(in);
                gButtonsOk = true;
                gRadarOut = uint8_t((in >> board::kRadarOutBit) & 1);
            } else {
                gButtons = 0;  // U22 missing: no stuck TALK
                gVolButtons = 0;
                gButtonsOk = false;
                gRadarOut = 2;
            }
            uint32_t want = gDisplay.load();
            if (want != shown) {
                const char text[3] = {char(want), char(want >> 8), char(want >> 16)};
                gDisplayOk = gTm.show(text, uint8_t(want >> 24), 4);
                shown = want;
            }
        }
        {
            static uint8_t applied[3] = {0, 0, 0};
            static const int ch[3] = {pins::pwm::LED_WHITE, pins::pwm::LED_IR, pins::pwm::LED_OTHER};
            for (int i = 0; i < 3; i++) {
                uint8_t v = gLamps[i].load() ? 1 : 0;  // on / off: the 50 Hz servo PWM would flicker a lamp
                if (v == applied[i]) continue;
                applied[i] = v;
                if (v) gPwm.fullOn(ch[i]);
                else gPwm.fullOff(ch[i]);
            }
            static uint32_t rgbShown = 0xffffffff;
            uint32_t rgb = gRgb.load();
            if (rgb != rgbShown) {
                rgbShown = rgb;
                rgbLedWrite(pins::RGB_LED_GPIO, uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb));  // RMT, GRB order handled
            }
        }
        {
            // Camera shutter servo (signal RC_OTHER, header J8). Its 5 V is on only while it moves and for half a
            // second after, so it does not hum or warm up. Slow = 6 us a step (about 4.5 s for a quarter turn),
            // fast = 60 us a step. The first move after power-up jumps: the paddle's place is not known then.
            static int cur = 0, rest = 0;
            static bool powered = false;
            const uint32_t w = gShutter.load();
            const int target = int(w & 0xffff);
            if (target && cur != target) {
                I2cLock lock;
                if (!powered) {
                    gPwm.fullOn(pins::pwm::RC_PWR);
                    powered = true;
                }
                const int step = (w & 0x10000u) ? 6 : 60;
                cur = cur == 0 ? target : cur < target ? min(cur + step, target) : max(cur - step, target);
                gPwm.servoUs(pins::pwm::RC_OTHER, cur);
                rest = 17;
            } else if (powered && --rest <= 0) {
                I2cLock lock;
                gPwm.fullOff(pins::pwm::RC_OTHER);
                gPwm.fullOff(pins::pwm::RC_PWR);
                powered = false;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(30));  // ~30 button reads a second; each one is a 2-byte I2C read
    }
}
I2SClass gMic, gSpk;
NetworkUDP gUdp;
Preferences gPrefs;
bool gFsOk = false;  // the data partition is mounted (it is formatted the first time)

// ---- HAL for the core ----------------------------------------------------------------
class Board : public ic::INet, public ic::ILinks, public ic::IPower, public ic::IPanel, public ic::IStore, public ic::ILog, public ic::IDiag,
              public ic::ILamps, public ic::IFirmware, public ic::IClips {
public:
    // Fall-back (R3.1): the bootloader starts a new image "pending"; if it restarts for any reason before
    // confirm(), the old image comes back. verifyRollbackLater() below keeps Arduino from confirming at start.
    bool pending() override {
        esp_ota_img_states_t st;
        return esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
    }
    void confirm() override { esp_ota_mark_app_valid_cancel_rollback(); }
    void reject() override { esp_ota_mark_app_invalid_rollback_and_reboot(); }
    // Recorded emergency messages, loaded from the SD card at start (loadClips).
    struct Clip {
        const char* name;
        int16_t* pcm;
        size_t n;
    };
    Clip clips[3] = {{"lockdown", nullptr, 0}, {"evacuate", nullptr, 0}, {"shelter", nullptr, 0}};
    const int16_t* clip(const char* name, size_t* samples) override {
        for (const Clip& c : clips)
            if (c.n && !strcmp(c.name, name)) {
                *samples = c.n;
                return c.pcm;
            }
        return nullptr;
    }
    // Firmware update over the network (R3.0): Arduino's Update writes the spare OTA slot (erasing each
    // 4 KB block as it gets there) and only switches the boot slot in end(), after its own image check.
    // Runs on the audio task: one 4 KB piece is roughly one block erase + write. To time on hardware.
    bool begin(size_t size) override {
        if (Update.isRunning()) Update.abort();
        return Update.begin(size, U_FLASH);
    }
    bool write(const uint8_t* data, size_t len) override { return Update.write(const_cast<uint8_t*>(data), len) == len; }
    bool finish(bool commit) override {
        if (!commit) {
            Update.abort();
            return true;
        }
        return Update.end(false);
    }
    std::string error() override { return Update.errorString(); }

    void set(ic::Lamp lamp, uint8_t pct) override { gLamps[int(lamp)] = pct; }
    void setShutter(uint16_t us, bool slow) override { gShutter = uint32_t(us) | (slow ? 0x10000u : 0u); }
    void setRgb(uint8_t r, uint8_t g, uint8_t b) override { gRgb = uint32_t(r) << 16 | uint32_t(g) << 8 | b; }
    // Network: one UDP socket on the multicast group. Ethernet and Wi-Fi carry the same IP
    // (10.42.<floor>.<room>); useLink() makes the active one lwIP's default interface, which is
    // where multicast goes out, and re-joins the group so IGMP is sent on it.
    // To check on hardware: unicast replies (web page) while both links are up.
    // An access-point unit has a second socket, tied to its Wi-Fi side (apSock_). What it sends goes out on both sides,
    // and what comes in on one side is passed on to the other, so portable units and wired rooms hear each other.
    // To check on hardware: all of the access-point code (setAp, the passing on, wifiSees).
    void send(const uint8_t* d, size_t n) override {
        if (apSock_ < 0 || link_ == ic::LinkType::Ethernet) wired(d, n);
        apSend(d, n);
    }
    size_t recv(uint8_t* buf, size_t cap) override {
        if (apSock_ >= 0) {
            int n = ::recv(apSock_, buf, cap, 0);  // from a Wi-Fi client
            if (n > 0) {
                if (seenBefore(buf, size_t(n))) return 0;
                if (link_ == ic::LinkType::Ethernet) wired(buf, size_t(n));
                return size_t(n);
            }
        }
        int n = gUdp.parsePacket();
        if (n <= 0) return 0;
        n = gUdp.read(buf, cap);
        if (n <= 0) return 0;
        if (apSock_ >= 0) {  // the main socket hears the Wi-Fi side too: a packet taken above is dropped here
            if (seenBefore(buf, size_t(n))) return 0;
            if (link_ == ic::LinkType::Ethernet) apSend(buf, size_t(n));
        }
        return size_t(n);
    }
    bool ethernetUp() override { return ETH.linkUp(); }
    bool wifiUp() override { return apSock_ >= 0 || (wifiOn_ && WiFi.status() == WL_CONNECTED); }
    void useLink(ic::LinkType link) override {
        link_ = link;
        esp_netif_t* nif = nullptr;
        if (link == ic::LinkType::Ethernet) nif = esp_netif_get_handle_from_ifkey("ETH_DEF");
        if (link == ic::LinkType::WiFi) nif = esp_netif_get_handle_from_ifkey(apSock_ >= 0 ? "WIFI_AP_DEF" : "WIFI_STA_DEF");
        if (nif) esp_netif_set_default_netif(nif);
        gUdp.stop();
        gUdp.beginMulticast(IPAddress(239, 255, 42, 1), ic::kAudioPort);
    }
    void setAddress(const ic::UnitId& id) override {
        uint8_t ip[4];
        ic::ipForUnit(id, ip);
        IPAddress me(ip[0], ip[1], ip[2], ip[3]), gw(ip[0], ip[1], 0, 1), mask(255, 255, 0, 0);
        ETH.config(me, gw, mask);
        if (wifiOn_) WiFi.config(me, gw, mask);
    }
    void setWifi(const std::string& ssid, const std::string& pass) override {
        if (apSock_ >= 0 && ssid.empty()) return;  // the access point keeps the radio
        WiFi.scanDelete();
        WiFi.disconnect(true);
        wifiOn_ = !ssid.empty();
        if (!wifiOn_) {
            WiFi.mode(WIFI_OFF);
            return;
        }
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);  // power save adds 100+ ms of latency to multicast
        WiFi.setAutoReconnect(true);
        uint8_t ip[4];
        ic::ipForUnit(gIntercomUnit, ip);
        WiFi.config(IPAddress(ip[0], ip[1], ip[2], ip[3]), IPAddress(ip[0], ip[1], 0, 1), IPAddress(255, 255, 0, 0));
        WiFi.begin(ssid.c_str(), pass.c_str());  // stays connected in the background for fast failover
    }
    // This unit as the access point: WPA2, channel 1, up to 8 clients. Its Wi-Fi side has the unit's address with the
    // second number one higher (10.43.x.y), so the two sides are different networks; clients keep their own fixed
    // addresses and need none from it.
    void setAp(const std::string& ssid, const std::string& pass) override {
        if (apSock_ >= 0) {
            ::close(apSock_);
            apSock_ = -1;
            WiFi.softAPdisconnect(true);
        }
        if (ssid.empty()) return;
        wifiOn_ = false;
        WiFi.disconnect(true);
        WiFi.mode(WIFI_AP);
        WiFi.setSleep(false);
        uint8_t ip[4];
        ic::ipForUnit(gIntercomUnit, ip);
        IPAddress me(ip[0], uint8_t(ip[1] + 1), ip[2], ip[3]);
        WiFi.softAPConfig(me, me, IPAddress(255, 255, 0, 0));
        if (!WiFi.softAP(ssid.c_str(), pass.c_str(), 1, 0, 8)) return;
        int s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s < 0) return;
        int one = 1;
        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        struct ifreq ifr = {};
        esp_netif_t* nif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
        if (nif) esp_netif_get_netif_impl_name(nif, ifr.ifr_name);
        ::setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, &ifr, sizeof(ifr));  // only what comes in on the Wi-Fi side
        struct sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port = htons(ic::kAudioPort);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        struct ip_mreq m = {};
        m.imr_multiaddr.s_addr = inet_addr("239.255.42.1");
        m.imr_interface.s_addr = uint32_t(me);
        uint8_t loop = 0;
        if (::bind(s, (struct sockaddr*)&a, sizeof(a)) < 0 || ::setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof(m)) < 0) {
            ::close(s);
            return;
        }
        ::setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &m.imr_interface, sizeof(m.imr_interface));
        ::setsockopt(s, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop));
        ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL, 0) | O_NONBLOCK);
        apSock_ = s;
    }
    // Which of these networks is in range: answers from the last scan and starts the next one (in the background).
    int wifiSees(const std::vector<std::string>& ssids) override {
        if (!wifiOn_) return -1;
        int found = -1, n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) return -1;
        for (size_t k = 0; n > 0 && k < ssids.size() && found < 0; k++)
            for (int i = 0; i < n; i++)
                if (WiFi.SSID(i) == ssids[k].c_str()) {
                    found = int(k);
                    break;
                }
        WiFi.scanDelete();
        WiFi.scanNetworks(true, false, false, 120);
        return found;
    }
    void wired(const uint8_t* d, size_t n) {
        gUdp.beginPacket(IPAddress(239, 255, 42, 1), ic::kAudioPort);
        gUdp.write(d, n);
        gUdp.endPacket();
    }
    void apSend(const uint8_t* d, size_t n) {
        if (apSock_ < 0) return;
        struct sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(ic::kAudioPort);
        to.sin_addr.s_addr = inet_addr("239.255.42.1");
        ::sendto(apSock_, d, n, 0, (struct sockaddr*)&to, sizeof(to));
    }
    // Was this very packet handled in the last 60 ms? (It reaches both sockets of an access-point unit.)
    bool seenBefore(const uint8_t* d, size_t n) {
        uint32_t h = 2166136261u, now = millis();
        for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
        for (auto& e : seen_)
            if (e.hash == h && e.len == n && now - e.at < 60) return true;
        seen_[seenAt_++ % (sizeof(seen_) / sizeof(seen_[0]))] = {h, uint16_t(n), now};
        return false;
    }
    struct Seen { uint32_t hash; uint16_t len; uint32_t at; };
    Seen seen_[32] = {};
    unsigned seenAt_ = 0;
    int apSock_ = -1;
    ic::LinkType link_ = ic::LinkType::None;
    ic::UnitId gIntercomUnit;  // the unit's current id, for the Wi-Fi address

    ic::PowerState read() override { return gPmu.read(); }

    // Panel: the panel task does the slow I2C work; these just exchange the latest state.
    uint8_t buttons() override { return gButtons.load(); }
    uint8_t volumeButtons() override { return gVolButtons.load(); }
    void show(const char* t, uint8_t dots) override {
        gDisplay = uint32_t(uint8_t(t[0])) | uint32_t(uint8_t(t[1])) << 8 | uint32_t(uint8_t(t[2])) << 16 | uint32_t(dots) << 24;
    }

    // "selftest": which chips answer and what the links are doing.
    uint8_t outputFaults() override {
        uint16_t tr = gPwm.tripped();
        uint8_t out = 0;
        for (size_t i = 0; i < sizeof(kOutputs) / sizeof(kOutputs[0]); i++)
            if (tr & (1u << kOutputs[i].ch)) out |= uint8_t(1u << i);
        return out;
    }
    std::string boardTest() override {
        std::string r;
        auto line = [&r](bool ok, const char* what) {
            r += ok ? "ok " : "FAIL ";
            r += what;
            r += "\n";
        };
        line(i2cPresent(kTca9555), "I2C: TCA9555 I/O expander (0x20)");
        line(i2cPresent(board::kButtonExpanderAddr), "I2C: TCA9555 button expander U22 (0x21)");
        line(i2cPresent(kPca9685), "I2C: PCA9685 servo/lamp driver (0x40)");
        {
            uint16_t in = gExp.inputs();
            bool ok = in != 0xffff || i2cPresent(kTca9555);
            uint16_t tr = gOutputFaults.load();
            for (const auto& o : kOutputs) {
                bool flag = !(in & (1u << o.bit));
                if (flag && !gPwm.isOn(o.ch)) ok = false;  // a switch that is off should never flag
                if (tr & (1u << o.ch)) {
                    char t[80];
                    snprintf(t, sizeof(t), "output %s tripped (over-current / overheated) since boot", o.name);
                    line(false, t);
                }
            }
            line(ok, "output switch fault lines idle (SY6288 OCB on U21 P04-P07, P11, P16, P17)");
        }
        line(i2cPresent(kAxp2101), "I2C: AXP2101 power manager (0x34)");
        {
            ic::PowerState p = gPmu.read();
            char pb[80];
            snprintf(pb, sizeof(pb), "power: %s, battery %s %u %%", p.source == ic::PowerSource::PoE ? "PoE/USB" : "battery",
                     p.hasBattery ? "present" : "absent", unsigned(p.batteryPct));
            line(true, pb);
        }
        line(gDisplayOk.load(), "TM1637 display answers");
        line(ETH.linkUp(), "Ethernet link (PoE cable)");
        char b[96];
        snprintf(b, sizeof(b), "PSRAM %u KB, free heap %u KB", unsigned(ESP.getPsramSize() / 1024), unsigned(ESP.getFreeHeap() / 1024));
        line(ESP.getPsramSize() > 0, b);
        return r;
    }

    ic::UnitId loadUnit() override {
        ic::UnitId id;
        id.room = gPrefs.getUShort("room", 0);
        gIntercomUnit = id;
        return id;
    }
    void saveUnit(const ic::UnitId& id) override {
        gPrefs.putUShort("room", id.room);
        gIntercomUnit = id;
    }
    // The office page's plan: one file in the data partition (LittleFS). Written to a second file first, so a power cut
    // during the write leaves the old one.
    bool hasBlobs() const override { return gFsOk; }
    bool saveBlob(const char* name, const std::string& data) override {
        if (!gFsOk) return false;
        const String path = String("/") + name, tmp = path + ".new";
        File f = LittleFS.open(tmp, "w");
        if (!f) return false;
        const size_t n = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
        f.close();
        if (n != data.size()) {
            LittleFS.remove(tmp);
            return false;
        }
        LittleFS.remove(path);
        return LittleFS.rename(tmp, path);
    }
    bool loadBlob(const char* name, std::string* out) override {
        out->clear();
        if (!gFsOk) return false;
        File f = LittleFS.open(String("/") + name, "r");
        if (!f) return false;
        out->resize(f.size());
        const size_t n = f.read(reinterpret_cast<uint8_t*>(&(*out)[0]), out->size());
        f.close();
        if (n != out->size()) out->clear();
        return !out->empty();
    }
    void removeBlob(const char* name) override {
        if (!gFsOk) return;
        const String path = String("/") + name;
        LittleFS.remove(path);
        LittleFS.remove(path + ".new");
    }
    std::string loadText(const char* key) override { return gPrefs.getString(key, "").c_str(); }
    void saveText(const char* key, const std::string& v) override { gPrefs.putString(key, v.c_str()); }
    void log(const char* m) override { Serial.println(m); }

private:
    bool wifiOn_ = false;
};

Board gBoard;

// ---- LoRa radio: RFM95 (SX1276, U19). DRAFT: compiles, never run on a board ---------------------------
// The radio shares the SPI bus with the W5500. ETH.begin() in setup() sets that bus up on SPI3 with ESP-IDF's
// SPI master driver and adds the W5500 as one device on it. The radio is added here as a second device on the
// same bus with its own chip select (GPIO13). The driver gives the bus to one device at a time, so the Ethernet
// task and the audio task cannot talk on it at once. To check on hardware: that Ethernet keeps working with the
// radio on, and how long a radio access waits while the W5500 reads a full frame (expected: under 1 ms).
// No interrupt: DIO0 is on U21 P14 (pins::exp::LORA_IRQ), an I2C expander input, so this
// driver reads the radio's own interrupt flags over SPI instead (the core asks once per 20 ms audio frame).
// Each access is a few bytes at 4 MHz. Only begin() is slow (an 11 ms reset): it runs at start or on "lora on".
// 125, 250 and 500 kHz (errata 2.1 is applied for each; 2.3 is only for bandwidths under 62.5 kHz). Frames up to 255
// bytes: the school's messages are short, other people's Reticulum frames are not.
class Sx1276 : public ic::LoraRadio {
public:
    bool begin(const ic::LoraConfig& c) override {
        ok_ = tx_ = false;
        if (!dev_) {
            spi_device_interface_config_t d = {};
            d.mode = 0;
            d.clock_speed_hz = 4000000;  // the SX1276 takes up to 10 MHz
            d.spics_io_num = pins::LORA_CS;
            d.queue_size = 1;
            d.address_bits = 8;  // the register number, bit 7 = write
            if (!txb_) txb_ = static_cast<uint8_t*>(heap_caps_malloc(kBuf, MALLOC_CAP_DMA));
            if (!rxb_) rxb_ = static_cast<uint8_t*>(heap_caps_malloc(kBuf, MALLOC_CAP_DMA));
            if (!txb_ || !rxb_ || spi_bus_add_device(SPI3_HOST, &d, &dev_) != ESP_OK) {
                dev_ = nullptr;
                Serial.println("LoRa: the SPI bus is not set up (did Ethernet start?)");
                return false;
            }
        }
        gExp.set(pins::exp::LORA_RST, false);
        delay(1);
        gExp.set(pins::exp::LORA_RST, true);
        delay(10);
        if (rd(0x42) != 0x12) {  // RegVersion
            Serial.println("no LoRa radio fitted (the SX1276 version register does not read 0x12)");
            return false;
        }
        wr(0x01, 0x80);  // RegOpMode: sleep, LoRa mode (the mode bit only changes in sleep), high-band registers
        const uint64_t frf = (uint64_t(c.freqHz) << 19) / 32000000u;  // 32 MHz crystal
        wr(0x06, uint8_t(frf >> 16));
        wr(0x07, uint8_t(frf >> 8));
        wr(0x08, uint8_t(frf));
        const int p = c.powerDbm < 2 ? 2 : c.powerDbm > 17 ? 17 : c.powerDbm;
        wr(0x09, uint8_t(0x80 | (p - 2)));  // RegPaConfig: PA_BOOST pin (the only output the RFM95 has), 2-17 dBm
        wr(0x4D, 0x84);                     // RegPaDac: the +20 dBm mode stays off
        wr(0x0B, 0x2B);                     // RegOcp: current limit 100 mA
        wr(0x0C, 0x23);                     // RegLna: highest gain, boost on
        wr(0x0E, 0x00);                     // FIFO: transmit and receive both start at 0
        wr(0x0F, 0x00);
        const int cr = c.cr < 5 ? 5 : c.cr > 8 ? 8 : c.cr;
        const int sf = c.sf < 7 ? 7 : c.sf > 12 ? 12 : c.sf;
        const int bw = c.bwHz <= 125000 ? 7 : c.bwHz <= 250000 ? 8 : 9;  // 125, 250, 500 kHz
        const bool ldro = double(1u << sf) * 1000.0 / (c.bwHz <= 125000 ? 125000.0 : c.bwHz <= 250000 ? 250000.0 : 500000.0) > 16.0;
        wr(0x1D, uint8_t(bw << 4 | (cr - 4) << 1));       // RegModemConfig1: bandwidth, coding rate, explicit header
        wr(0x1E, uint8_t(sf << 4 | 0x04));                // RegModemConfig2: spreading factor, CRC on
        wr(0x26, uint8_t(0x04 | (ldro ? 0x08 : 0)));      // RegModemConfig3: automatic gain; low data rate mode for symbols over 16 ms
        wr(0x20, uint8_t(c.preamble >> 8));               // preamble length, symbols
        wr(0x21, uint8_t(c.preamble));
        wr(0x39, 0x12);                           // sync word: private network (not LoRaWAN)
        wr(0x31, uint8_t((rd(0x31) & 0xF8) | 0x03));  // RegDetectOptimize for SF7-12
        wr(0x37, 0x0A);                           // RegDetectionThreshold for SF7-12
        if (bw == 9) {
            wr(0x36, 0x02);  // SX1276 errata 2.1: better sensitivity at 500 kHz, 862-1020 MHz
            wr(0x3A, 0x64);
        } else {
            wr(0x36, 0x03);  // ... and for the other bandwidths (the chip picks 0x3A itself)
        }
        ok_ = true;
        listen();
        return true;
    }
    // Starts a transmission and returns (a 60-byte message at SF9 is about 90 ms on the air). busy() ends it.
    bool send(const uint8_t* data, size_t n) override {
        if (!ok_ || tx_ || !n || n > kBuf) return false;
        wr(0x01, 0x81);  // standby
        wr(0x0D, 0x00);  // FIFO pointer
        xfer(0x80, data, nullptr, n);
        wr(0x22, uint8_t(n));  // payload length
        wr(0x40, 0x40);        // DIO0 = transmit done
        wr(0x12, 0xFF);        // clear the interrupt flags
        wr(0x01, 0x83);        // transmit
        tx_ = true;
        txStart_ = millis();
        return true;
    }
    bool busy() override {
        if (!tx_) return false;
        const bool done = (rd(0x12) & 0x08) != 0;  // TxDone
        if (done || millis() - txStart_ > 3000) {   // 3 s: longer than any message at SF12
            if (!done) Serial.println("LoRa: a transmission did not end; receiving again");
            tx_ = false;
            listen();
        }
        return tx_;
    }
    int receive(uint8_t* buf, size_t max, int* rssi, float* snr) override {
        if (!ok_ || (tx_ && busy())) return 0;  // nothing is heard while sending
        const uint8_t irq = rd(0x12);
        if (!(irq & 0x40)) return 0;  // RxDone
        size_t n = rd(0x13);          // bytes in the packet
        if (n > max || n > kBuf) n = 0;
        if (n) {
            wr(0x0D, rd(0x10));  // FIFO pointer = start of this packet
            xfer(0x00, nullptr, buf, n);
        }
        const int s = int8_t(rd(0x19));  // signal to noise, in quarter dB
        *snr = s / 4.0f;
        *rssi = -157 + int(rd(0x1A)) + (s < 0 ? s / 4 : 0);  // high-band formula
        wr(0x12, 0xFF);
        return (irq & 0x20) ? 0 : int(n);  // CRC error: dropped
    }
    void sleep() override {
        if (ok_) wr(0x01, 0x80);
        ok_ = tx_ = false;
    }

private:
    static constexpr size_t kBuf = 256;
    void listen() {
        wr(0x40, 0x00);  // DIO0 = receive done
        wr(0x12, 0xFF);
        wr(0x01, 0x85);  // receive, until told otherwise
    }
    // One SPI access: the register number, then n bytes out (tx) or in (rx).
    void xfer(uint8_t addr, const uint8_t* tx, uint8_t* rx, size_t n) {
        spi_transaction_t t = {};
        t.addr = addr;
        t.length = 8 * n;
        if (tx) memcpy(txb_, tx, n);
        else memset(txb_, 0, n);
        t.tx_buffer = txb_;
        t.rx_buffer = rx ? rxb_ : nullptr;
        if (spi_device_polling_transmit(dev_, &t) != ESP_OK) {
            if (rx) memset(rx, 0, n);
            return;
        }
        if (rx) memcpy(rx, rxb_, n);
    }
    void wr(uint8_t reg, uint8_t v) { xfer(uint8_t(reg | 0x80), &v, nullptr, 1); }
    uint8_t rd(uint8_t reg) {
        uint8_t v = 0;
        xfer(reg, nullptr, &v, 1);
        return v;
    }
    spi_device_handle_t dev_ = nullptr;
    uint8_t *txb_ = nullptr, *rxb_ = nullptr;
    bool ok_ = false, tx_ = false;
    uint32_t txStart_ = 0;
};
Sx1276 gLora;

// Echo canceller: ESP-SR's esp_aec, with the portable NLMS canceller as the fallback if it can't
// start. Next step (roadmap 1.6a): the full ESP-SR audio front end with both mics.
ic::NlmsAec gNlms(1024, 0);
board::EspSrAec* gEspAec = nullptr;
ic::Intercom* gIntercom = nullptr;

// USB serial console: loop() collects lines, the audio task runs them between frames so the
// core is only ever touched from one thread. Same commands as over the network ("help").
struct ConsoleLine { char text[160]; };
QueueHandle_t gConsole;

// Web interface on port 80. The WebServer runs in loop(); each request is handed to the audio
// task (which owns the core) and loop() waits for the answer.
WebServer gHttp(80);
ic::WebUi* gWeb = nullptr;
struct WebJob {
    const ic::HttpRequest* req;
    ic::HttpResponse* resp;
    SemaphoreHandle_t done;
};
QueueHandle_t gWebJobs;

// ---- camera (R3.1): emergencies only --------------------------------------------------------
// Powered and started for the first picture, switched off again when the emergency ends (loop) and
// before any restart (GPIO46 carries a camera line: see Pins.h). Not yet run on hardware.
bool gCamOn = false;
bool cameraOn() {
    if (gCamOn) return true;
    gExp.set(pins::exp::CAM_PWR, false);  // low = Q1 on
    delay(150);
    camera_config_t c = {};
    c.pin_pwdn = -1;
    c.pin_reset = -1;
    c.pin_xclk = pins::CAM_XCLK;
    c.pin_sccb_sda = pins::CAM_SIOD;
    c.pin_sccb_scl = pins::CAM_SIOC;
    c.pin_d0 = pins::CAM_D0;
    c.pin_d1 = pins::CAM_D1;
    c.pin_d2 = pins::CAM_D2;
    c.pin_d3 = pins::CAM_D3;
    c.pin_d4 = pins::CAM_D4;
    c.pin_d5 = pins::CAM_D5;
    c.pin_d6 = pins::CAM_D6;
    c.pin_d7 = pins::CAM_D7;
    c.pin_vsync = pins::CAM_VSYNC;
    c.pin_href = pins::CAM_HREF;
    c.pin_pclk = pins::CAM_PCLK;
    c.xclk_freq_hz = 20000000;
    c.ledc_timer = LEDC_TIMER_0;
    c.ledc_channel = LEDC_CHANNEL_0;
    c.pixel_format = PIXFORMAT_JPEG;
    c.frame_size = FRAMESIZE_VGA;
    c.jpeg_quality = 12;
    c.fb_count = 1;
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.grab_mode = CAMERA_GRAB_LATEST;
    c.sccb_i2c_port = 1;  // Wire uses port 0
    if (esp_camera_init(&c) != ESP_OK) {
        gExp.set(pins::exp::CAM_PWR, true);
        return false;
    }
    gCamOn = true;
    return true;
}
void cameraOff() {
    if (!gCamOn) return;
    esp_camera_deinit();
    gExp.set(pins::exp::CAM_PWR, true);
    gCamOn = false;
}

void onHttp() {
    ic::HttpRequest req;
    req.method = gHttp.method() == HTTP_POST ? "POST" : gHttp.method() == HTTP_GET ? "GET" : "OTHER";
    req.path = gHttp.uri().c_str();
    req.authorization = gHttp.header("Authorization").c_str();
    req.xIntercom = gHttp.header("X-Intercom").c_str();
    if (gHttp.hasArg("plain")) req.body = gHttp.arg("plain").c_str();
    ic::HttpResponse resp;
    resp.status = 503;
    resp.body = "busy";
    static SemaphoreHandle_t done = xSemaphoreCreateBinary();
    WebJob job{&req, &resp, done};
    if (xQueueSend(gWebJobs, &job, 0) == pdTRUE) xSemaphoreTake(done, portMAX_DELAY);
    gHttp.sendHeader("Cache-Control", "no-store");
    gHttp.sendHeader("X-Frame-Options", "DENY");
    if (resp.askLogin) gHttp.sendHeader("WWW-Authenticate", ("Basic realm=\"" + resp.realm + "\"").c_str());
    if (resp.camera) {  // the core allowed a picture (an emergency is on): take it here, off the audio task
        camera_fb_t* fb = cameraOn() ? esp_camera_fb_get() : nullptr;
        if (fb) {
            gHttp.send_P(200, "image/jpeg", reinterpret_cast<const char*>(fb->buf), fb->len);
            esp_camera_fb_return(fb);
            return;
        }
        resp.status = 503;
        resp.contentType = "text/plain; charset=utf-8";
        resp.body = "the camera did not answer";
    }
    gHttp.send(resp.status, resp.contentType.c_str(), resp.body.c_str());
}

void audioTask(void*) {
    static int16_t mic[ic::kFrameSamples], spk[ic::kFrameSamples];
    esp_task_wdt_add(nullptr);  // a hung audio loop restarts the unit (see setup)
    for (;;) {
        esp_task_wdt_reset();
        ConsoleLine line;
        if (xQueueReceive(gConsole, &line, 0) == pdTRUE) {
            Serial.println(gIntercom->command(line.text).c_str());
        }
        WebJob job;
        if (xQueueReceive(gWebJobs, &job, 0) == pdTRUE) {
            *job.resp = gWeb->handle(*job.req);
            xSemaphoreGive(job.done);
        }
        // Blocks until 20 ms of mic samples are in: the I2S clock paces everything.
        if (gMic.readBytes(reinterpret_cast<char*>(mic), sizeof(mic)) != sizeof(mic)) continue;
        {  // the people sensor: a few bytes each frame
            uint8_t rb[64];
            int n = Serial1.available();
            if (n > 0) {
                n = int(Serial1.read(rb, size_t(n > 64 ? 64 : n)));
                if (n > 0) gIntercom->radarBytes(rb, size_t(n));
            }
            const uint8_t out = gRadarOut.load();
            if (out < 2) gIntercom->radarOut(out == 1);
        }
        gIntercom->processFrame(mic, spk);
        gSpk.write(reinterpret_cast<uint8_t*>(spk), sizeof(spk));
    }
}

const char* resetReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_SW: return "software restart";
        case ESP_RST_PANIC: return "crash";
        case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "watchdog";
        case ESP_RST_BROWNOUT: return "brown-out (power dip)";
        case ESP_RST_EXT: return "reset button";
        default: return "other";
    }
}

// Firmware update from the SD card: /firmware.bin is written to the other OTA slot, renamed to
// /firmware.done (or /firmware.bad), and the unit restarts into it. No card or no file: nothing.
void sdUpdate() {
    SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0);
    if (!SD_MMC.begin("/sdcard", true)) return;  // 1-bit mode
    File f = SD_MMC.open("/firmware.bin");
    if (!f) {
        SD_MMC.end();
        return;
    }
    size_t size = f.size();
    Serial.printf("SD card: updating from /firmware.bin (%u bytes)\n", unsigned(size));
    bool ok = Update.begin(size) && Update.writeStream(f) == size && Update.end(true);
    f.close();
    SD_MMC.rename("/firmware.bin", ok ? "/firmware.done" : "/firmware.bad");
    SD_MMC.end();
    Serial.printf("SD card: update %s\n", ok ? "written, restarting" : (String("FAILED: ") + Update.errorString()).c_str());
    if (ok) {
        delay(200);
        ESP.restart();
    }
}

// Recorded emergency messages: /msg/lockdown.wav, /msg/evacuate.wav, /msg/shelter.wav on the SD card,
// each a plain WAV (16 kHz, mono, 16 bit, 44-byte header), up to 30 s. Read into PSRAM once at start, so
// nothing reads the card while audio runs. Not yet run on hardware.
void loadClips() {
    SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0);
    if (!SD_MMC.begin("/sdcard", true)) return;
    for (Board::Clip& c : gBoard.clips) {
        File f = SD_MMC.open((String("/msg/") + c.name + ".wav").c_str());
        if (!f) continue;
        uint8_t h[44];
        bool ok = f.read(h, 44) == 44 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVEfmt ", 8) && h[20] == 1 && h[22] == 1 &&
                  (h[24] | h[25] << 8 | h[26] << 16) == 16000 && h[34] == 16 && !memcmp(h + 36, "data", 4);
        size_t bytes = ok ? std::min<size_t>(f.size() - 44, 30u * 16000u * 2u) & ~size_t(1) : 0;
        if (bytes && (c.pcm = static_cast<int16_t*>(ps_malloc(bytes))) != nullptr && f.read(reinterpret_cast<uint8_t*>(c.pcm), bytes) == bytes)
            c.n = bytes / 2;
        Serial.printf("SD card: /msg/%s.wav %s\n", c.name, c.n ? "loaded" : "NOT usable (needs 16 kHz, mono, 16-bit WAV)");
        f.close();
    }
    SD_MMC.end();
}

}  // namespace

// Arduino confirms a new image as soon as it starts unless this says to wait: the core confirms it after
// a minute of running with a network link (Intercom.cpp, "Fall-back").
extern "C" bool verifyRollbackLater() { return true; }

void setup() {
    // Lamps, MISC outputs and servo power off before anything else (see Pwm::safeOff): the
    // PCA9685 turns them all on at power-up. Until a board revision adds an inverting stage, they
    // are on from power-up until here (ESP32 boot, about 0.3 s).
    gI2c = xSemaphoreCreateRecursiveMutex();
    Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);
    gPwm.safeOff();
    Serial.begin(115200);
    Serial.printf("intercom firmware %s, reset: %s\n", ic::kFirmwareVersion, resetReason());
    sdUpdate();
    loadClips();
    gPrefs.begin("intercom", false);
    gFsOk = LittleFS.begin(true);
    gExp.begin();
    gPwm.begin();
    gPmu.begin();
    gExp.set(pins::exp::PWM_OE, false);  // enable PCA9685 outputs (all released)

    gMic.setPinsPdmRx(pins::MIC_CLK, pins::MIC_DATA);
    gMic.begin(I2S_MODE_PDM_RX, ic::kSampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    gSpk.setPins(pins::SPK_BCLK, pins::SPK_WS, pins::SPK_DOUT);
    gSpk.begin(I2S_MODE_STD, ic::kSampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);

    // The LoRa radio (U19) is on the same SPI bus: its chip select is held high, so it stays off the bus
    // whether the radio is used or not.
    pinMode(pins::LORA_CS, OUTPUT);
    digitalWrite(pins::LORA_CS, HIGH);
    // W5500 in polled mode: no INT pin on a GPIO (irq = -1), reset through the button expander U22 (P12, its only
    // output; every other U22 pin stays an input, so the rest of each port's output latch does not matter).
    ethReset(false);
    delay(2);
    ethReset(true);
    delay(10);
    ETH.begin(ETH_PHY_W5500, 1, pins::ETH_CS, -1, -1, SPI3_HOST, pins::SPI_SCLK, pins::SPI_MISO, pins::SPI_MOSI);

    // NLMS cost grows with taps; 1024 (64 ms) is the planned real-time limit on the S3 until
    // ESP-SR replaces it.
    ic::IntercomOptions io;
    io.maxTaps = 1024;
    uint64_t mac = ESP.getEfuseMac();
    io.unitUid = uint32_t(mac ^ (mac >> 32));  // unique per board: finds two units set to the same room
    io.hasCamera = true;  // the connector is there; a missing module answers "the camera did not answer"
    io.bootNote = resetReason();
    {
        esp_reset_reason_t rr = esp_reset_reason();
        io.bootFault = rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT || rr == ESP_RST_BROWNOUT;
    }
    if (esp_ota_get_last_invalid_partition()) io.bootNote += "; an update that failed its trial is in the spare slot";
    // Clock for timed events: SNTP in the background (the school's server if "ntp" was set over USB,
    // else public pools). Until it syncs, time() is near 1970 and the office console's "time" is used.
    {
        static String ntp = gBoard.loadText("ntp").c_str();
        configTime(0, 0, ntp.length() ? ntp.c_str() : "pool.ntp.org", "time.google.com");
    }
    io.utcNow = [] { return int64_t(time(nullptr)); };
    io.restart = [](bool download) {
        // download: the ROM stays in its USB flashing mode after this reset (as if BOOT were held)
        gExp.set(pins::exp::CAM_PWR, true);  // camera off before any restart (Pins.h: GPIO46)
        if (download) REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
        esp_restart();
    };
    gConsole = xQueueCreate(4, sizeof(ConsoleLine));
    gWebJobs = xQueueCreate(1, sizeof(WebJob));
    // Auto-tune's analysis runs in a low-priority task on core 0, so audio keeps going.
    io.runBackground = [](std::function<void()> job) {
        auto* j = new std::function<void()>(std::move(job));
        xTaskCreatePinnedToCore(
            [](void* arg) {
                auto* f = static_cast<std::function<void()>*>(arg);
                (*f)();
                delete f;
                vTaskDelete(nullptr);
            },
            "autotune", 16384, j, 1, nullptr, 0);
    };
    Serial1.setRxBufferSize(1024);
    Serial1.begin(256000, SERIAL_8N1, pins::RADAR_RX, -1);
    pinMode(pins::RADAR_RX, INPUT_PULLUP);  // quiet when no sensor is fitted
    gEspAec = new board::EspSrAec();
    ic::EchoCanceller& aec = gEspAec->ok() ? static_cast<ic::EchoCanceller&>(*gEspAec) : gNlms;
    Serial.printf("echo canceller: %s\n", gEspAec->ok() ? "ESP-SR" : "NLMS (ESP-SR did not start)");
    static ic::Intercom intercom(ic::Hal{&gBoard, &gBoard, &gBoard, &gBoard, &gBoard, &gBoard, &gBoard, &gBoard, &gBoard, &gBoard, &gLora}, aec, io);
    gIntercom = &intercom;
    intercom.begin();
    static ic::WebUi web(intercom);
    gWeb = &web;

    uint8_t ip[4];
    ic::ipForUnit(intercom.unit(), ip);
    ETH.config(IPAddress(ip[0], ip[1], ip[2], ip[3]), IPAddress(ip[0], ip[1], 0, 1), IPAddress(255, 255, 0, 0));
    gUdp.beginMulticast(IPAddress(239, 255, 42, 1), ic::kAudioPort);

    // Task watchdog: the audio task must check in every frame; 3 s without it restarts the unit.
    esp_task_wdt_config_t wdt = {3000, 0, true};
    esp_task_wdt_reconfigure(&wdt);
    xTaskCreatePinnedToCore(audioTask, "audio", 16384, nullptr, 20, nullptr, 1);
    xTaskCreatePinnedToCore(panelTask, "panel", 4096, nullptr, 2, nullptr, 0);
    // The Reticulum relay (LoraRelay.h): on core 0, away from audio. It does nothing unless this unit is the building's radio.
    intercom.loraRelayOwnTask();
    xTaskCreatePinnedToCore(
        [](void*) {
            for (;;) {
                gIntercom->loraRelayWork();
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        },
        "rns", 16384, nullptr, 3, nullptr, 0);
    Serial.printf("Reticulum relay: %s\n", ic::rns::crypto::available() ? "libsodium found" : "NO libsodium in this build: the relay stays off");

    static const char* kHeaders[] = {"Authorization", "X-Intercom"};
    gHttp.collectHeaders(kHeaders, 2);
    gHttp.onNotFound(onHttp);  // every path goes to WebUi, which routes and checks the login
    gHttp.begin();
}

void loop() {
    static ConsoleLine line;
    static size_t n = 0;
    while (Serial.available()) {
        char c = char(Serial.read());
        if (c == '\r') continue;
        if (c == '\n') {
            line.text[n] = 0;
            if (n) xQueueSend(gConsole, &line, 0);
            n = 0;
        } else if (n + 1 < sizeof(line.text)) {
            line.text[n++] = c;
        }
    }
    if (gCamOn && !gIntercom->cameraAllowed()) cameraOff();  // the emergency ended
    gHttp.handleClient();
    delay(5);
}
