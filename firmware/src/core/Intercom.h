// The intercom application: push-to-talk all-call with multi-talker mixing, echo
// cancellation with auto-tune and manual override, Ethernet/Wi-Fi link selection,
// room-number setup, status beacons and a command console (USB serial or network).
//
// The platform calls processFrame() once per 20 ms audio frame with the mic samples
// and sends the returned speaker samples to the amplifier.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "AudioCodec.h"
#include "Calibrator.h"
#include "Coupling.h"
#include "EchoCanceller.h"
#include "Hal.h"
#include "JitterBuffer.h"
#include "LoraLink.h"
#include "Mixer.h"
#include "Radar.h"
#include "RoomSetup.h"
#include "Schedule.h"

#include <map>
#include "Sounds.h"
#include "Tuning.h"

namespace ic {

struct IntercomOptions {
    int maxTaps = 2048;  // longest echo filter this platform can run in real time
    // Runs auto-tune's analysis off the audio thread (seconds on the S3). Empty = run it inline.
    std::function<void(std::function<void()>)> runBackground;
    uint32_t unitUid = 0;  // unique per board (the ESP32's MAC); finds two units set to the same room
    // Wall clock, UTC seconds (NTP on the board, the PC clock in the simulator); 0 = not known yet.
    // Without it the office console's "time" command sets the clock.
    std::function<int64_t()> utcNow;
    // Restarts the unit ("reboot"); download = into the ROM's USB flashing mode. Empty = not available.
    std::function<void(bool download)> restart;
    // R3.1
    bool hasCamera = false;   // the board can take a picture (the web page asks for one only in an emergency)
    std::string bootNote;     // why the unit started ("power on", "crash", "old firmware restored ..."), for the log
    bool bootFault = false;   // ...and whether that is a fault (crash, watchdog, brown-out, fall-back)
};

struct AudioStats {
    uint32_t framesPlayed = 0;   // received frames played out (all talkers)
    uint32_t concealed = 0;      // missing frames bridged by concealment
    uint32_t lateDrops = 0;      // frames that arrived after their playout time
};

// Where a console command came from. Some commands are refused from the network or web
// (the web password can only be set over USB).
enum class CmdSource : uint8_t { Local = 0, Network = 1, Web = 2 };

struct Peer {
    StatusPacket status;
    uint32_t lastFrame = 0;
    uint16_t syncSentRev = 0, syncSentHash = 0;
    uint32_t syncSent = 0;       // when this office unit last sent it the school-wide settings
    bool offlineLogged = false;  // "offline" went into the event log: "back online" follows
};

class Intercom {
public:
    Intercom(const Hal& hal, EchoCanceller& aec, IntercomOptions opt = IntercomOptions());

    void begin();
    void processFrame(const int16_t* mic, int16_t* speaker);

    // Console: one command line in, reply text out. Same commands over USB serial and the
    // network ("help" lists them). Call from the audio thread (or between frames).
    std::string command(const std::string& line, CmdSource src = CmdSource::Local);

    const TuneParams& params() const { return params_; }
    EchoCanceller& aec() { return aec_; }
    const UnitId& unit() const { return unit_; }
    PowerState power() const { return power_; }
    IStore& store() const { return *hal_.store; }
    // Firmware update over the network (R3.0): off until "netupdate on" is typed on the USB console.
    IFirmware* firmware() const { return hal_.fw; }
    bool netUpdateAllowed() const { return hal_.fw && hal_.store->loadText("netupdate") == "on"; }
    bool toneActive() const { return toneFrames_ > 0; }
    LinkType link() const { return link_; }
    bool transmitting() const { return transmitting_; }
    bool selfTesting() const { return testPhase_ != 0; }
    bool inSetup() const { return setup_.active(); }
    bool calibrating() const { return cal_.active(); }
    int calProgress() const { return cal_.progressPct(); }
    const CalResult* lastCal() const { return haveCal_ ? &cal_.result() : nullptr; }
    int talkersPlaying() const { return playing_; }
    const std::vector<Peer>& peers() const { return peers_; }
    // Every unit heard since start, with when it was last heard (peers() drops silent ones after 3.5 s).
    const std::vector<Peer>& known() const { return known_; }
    // Replies to commands this unit sent ("send ..."), oldest first, numbered so the web page can poll for new ones.
    struct ReplyLine {
        uint32_t n;
        UnitId from;
        std::string text;
    };
    const std::vector<ReplyLine>& replies() const { return replies_; }
    const std::vector<CouplingResult>& couplings() const { return couplings_; }          // doors closed
    const std::vector<CouplingResult>& couplingsOpen() const { return couplingsOpen_; }  // doors open
    float couplingDb(uint16_t room) const { return coupling(room); }  // louder of the two, -99 = not heard
    bool couplingTest() const { return couple_.active(); }
    uint8_t micLevel() const { return micLevel_; }
    uint8_t sentLevel() const { return sentLevel_; }
    uint8_t speakerLevel() const { return spkLevel_; }
    bool groupTalking() const { return frame_ < groupTalkUntil_; }  // another unit in our room is talking
    uint32_t frame() const { return frame_; }
    uint16_t group() const { return group_ ? group_ : unit_.room; }
    bool duplicate() const { return frame_ < dupUntil_; }
    // What the display shows besides the room number: "dUP", "E1 ", "E2 ", "Lo ", or empty.
    const char* fault() const;
    Fault faultCode() const;
    uint8_t outputFaults() const { return outFaults_; }
    // Web console talk: 16 kHz mono PCM from the office PC's microphone (via the web page). While it
    // keeps coming, this unit transmits it instead of its own mic, marked as coming from the office.
    // Returns how many samples are waiting (the page uses it to see the unit keeps up).
    size_t webTalk(const int16_t* pcm, size_t samples);
    void setWebTarget(const TalkTarget& t) { if (webState_ == 0) webTarget_ = t; }  // fixed for one press
    bool webTalking() const { return webState_ == 2; }
    bool muted() const { return muteUntil_ != 0; }
    bool talkHeld() const { return talkSince_ && frame_ - talkSince_ >= kTalkHeldFrames; }
    // Room calls (R2.0).
    void setTalkTarget(const TalkTarget& t) { talkTarget_ = t; }
    const TalkTarget& talkTarget() const { return talkTarget_; }
    bool inCall() const;            // a call to this room is playing (display CAL)
    bool canAnswer() const;         // TALK now answers the caller only (during a call and 10 s after)
    const UnitId& caller() const { return callFrom_; }
    bool callAnswered() const { return callAnswered_; }       // TALK answered the last call
    bool testsLocked() const { return !hal_.store->loadText("testpass").empty(); }  // installer tests need a password
    bool missedCall() const { return frame_ < missedUntil_; }  // a call went unanswered: slow blink until a button
    bool callingOffice() const { return callingOffice_; }
    uint16_t officeAlert() const { return ofcAlertUntil_ ? ofcAlertRoom_ : 0; }  // an office unit: the room it is ringing for
    bool chiming() const { return soundActive_ && sound_ == Sound::Chime; }
    // Timed events (R2.1).
    int64_t utcNow() const;  // 0 = no clock yet
    const Schedule& schedule() const { return sched_; }
    bool soundPlaying() const { return soundActive_; }
    Sound currentSound() const { return sound_; }
    // Lamp outputs: what the core is driving now (0-100 %). Other = the call / alarm light.
    uint8_t lampLevel(Lamp l) const { return lamp_[int(l)]; }
    uint32_t rgb() const { return rgb_; }  // 0xRRGGBB on the RGB status LED
    bool bootTesting() const { return bootT0_ != 0; }
    Codec sendCodec() const { return encoder_ ? encoder_->codec() : Codec::Pcm16; }
    AudioStats audioStats() const;
    // ---- R3.1 ----
    // Event log: faults and calls this unit saw: its own, and every other unit's (from their status
    // packets and the call audio on the network). Newest last, the last 200. Kept in memory only.
    enum class EventKind : uint8_t { Fault = 0, Call = 1, Info = 2 };
    struct Event {
        uint32_t n;
        int64_t utc;     // 0 = the clock was not set yet (frame tells how long after start)
        uint32_t frame;
        EventKind kind;
        uint16_t room;
        std::string text;
    };
    const std::vector<Event>& events() const { return events_; }
    // Emergency messages: a signal (and a recorded message, if the board has one) above bells and chimes.
    enum class Emergency : uint8_t { None = 0, Lockdown = 1, Evacuate = 2, Shelter = 3 };
    Emergency emergency() const { return emerg_; }
    // What an emergency sounds like here now: "signal" (tone and spoken message), "going silent" (lockdown only:
    // "Still in lockdown. Going silent.", a few times), "quiet" (display and lights only), "" (no emergency).
    const char* emergencySound() const;
    bool audioFault() const { return audioFault_; }  // the last speaker->microphone self-check failed
    uint8_t statusFlags() const;                     // StatusFlags of this unit, as sent in its status packet
    // The camera is for emergencies only: a picture is given out only while one is on at this unit.
    bool hasCamera() const { return opt_.hasCamera; }
    bool cameraAllowed() const { return opt_.hasCamera && (seqOn(kSeqCamera) || silentHelp()); }
    // Camera shutter (a paddle on a servo): Closed = over the lens; Open = lens free, paddle still inside the case
    // (silent help call, moved slowly and quietly); Flag = paddle out of the side of the case, so everyone sees the
    // camera is on (any emergency, moved fast).
    enum class Shutter : uint8_t { Closed = 0, Open = 1, Flag = 2 };
    Shutter shutter() const { return shutter_; }
    void noteCameraView();  // writes "camera viewed" into the event log (at most once a minute)
    // Settings backup: "key=value" lines, without passwords and keys. restoreLine takes one such line.
    std::string backupText() const;
    std::string restoreLine(const std::string& line);  // error text or ""
    // ---- R3.2: optional features. Each is off until "feature NAME on" (USB, web page, or a signed
    // network command, so the office can set all units at once).
    enum Feature : uint8_t {
        kFeatReason = 0x01,    // OFFICE pressed again while it rings, or held 1.5 s = "help needed"; one press is a question
        kFeatQueue = 0x02,     // calls to the office wait in order; the office unit's TALK answers the first
        kFeatZones = 0x04,     // page a named set of rooms
        kFeatDnd = 0x08,       // do not disturb for a set time (exams); the office and emergencies still get through
        kFeatQuiet = 0x10,     // quieter between two times of day
        kFeatSilent = 0x20,    // TALK and OFFICE held together 1 s = silent help call: no sound here, the office hears the room
        kFeatFailover = 0x40,
        kFeatLockdown = 0x80,  // the red button = lockdown on every unit at once; only the office page clears it
    };
    bool feature(Feature f) const { return (features_ & f) != 0; }
    uint8_t features() const { return features_; }
    uint8_t statusFlags2() const { return uint8_t((dnd() ? kStatus2Dnd : 0) | (silentHelp() ? kStatus2Silent : 0) | (emergMine_ ? kStatus2Red : 0) |
                                                          (lora_.on() && lora_.fitted() ? kStatus2Lora : 0)); }
    uint16_t officeRoom() const { return office_; }
    uint16_t officeStandIn() const { return office2_; }
    // The office units in order (up to 4): the first one that is online and has the current settings acts as the office.
    const std::vector<uint16_t>& offices() const { return offices_; }
    bool isOffice(uint16_t room) const;
    // Each office unit is registered with its board (the number from its MAC address), learned the first time it is seen.
    // Another board that turns up with an office unit's number is not used as an office unit until the office page accepts it.
    uint32_t officeBoard(uint16_t room) const;
    bool boardOk(uint16_t room, uint32_t uid) const;
    bool iAmOffice() const { return isOffice(unit_.room) && boardOk(unit_.room, opt_.unitUid); }
    std::vector<uint16_t> officeMismatch() const;  // office numbers answered by a board that is not the registered one
    // School-wide settings (office list, switches, zones, quiet hours, bells, self-check, console watch, time server) are
    // kept the same on every unit: the acting office unit sends them to any unit whose copy differs (a new or replaced
    // board, a unit that was off when something changed).
    // The office page's own data (plan, dots, areas, emergency steps) is kept on every office unit, so the page shows the
    // same from any of them. The page saves it on the unit it is open on; the other office units fetch the newest copy.
    // Bytes from the unit's mmWave people sensor, as they arrive (call from the audio task). radar() is what the unit
    // reports: nothing for 5 s = no sensor; a person is kept for 1 s after the sensor last saw them, so dots do not flicker.
    void radarBytes(const uint8_t* data, size_t n);
    RadarState radar() const;
    // The sensor's OUT pin (LD2410C on J21, read through U22 P13; high = someone there). It serves when no serial data
    // comes. It counts as a sensor once the pin has been seen low: a pin with nothing on it stays high.
    void radarOut(bool high);
    // People in the room: the most the sensor saw at once in the last 3 s, so a person it loses for a moment still counts
    // (0-3; the LD2450 follows three people at most, so 3 means three or more; a presence sensor gives 0 or 1).
    uint8_t people() const;
    // Minutes since the sensor last saw anyone: 0 = someone there now or under a minute, 254 = longer, 255 = nobody since it started.
    uint8_t radarQuietMin() const;
    bool siteAvailable() const { return hal_.store->hasBlobs(); }
    // Only office units keep the plan (any unit while no office list is set). A unit that is out of the list for
    // 5 minutes deletes its copy, so a former office unit used as a classroom does not carry the floor plan.
    bool siteHere() const { return siteAvailable() && (offices_.empty() || isOffice(unit_.room)); }
    uint16_t siteRev() const { return siteRev_; }
    uint16_t siteHash() const { return siteHash_; }
    uint32_t siteSize() const { return siteSize_; }
    std::string siteText();                        // "" = none here
    std::string sitePut(const std::string& text);  // from the office page; "" = saved
    uint16_t syncRev() const { return syncRev_; }
    uint16_t syncHash() const { return syncHash_; }
    // The office page (/school) reads this unit every 2 s while it is open on a PC. With "consolewatch N" the acting office
    // unit chirps every 30 s once nothing has read it for N minutes, so a closed page or a PC that is off is noticed.
    void consoleSeen() { conSeen_ = frame_; }
    bool consoleMissing() const { return conMissing_; }
    // The chirp can be quieted at the unit when the PC cannot be put right at once: OFFICE held 3 s while it chirps
    // (or "consolewatch quiet [MIN]") stops it for an hour. Calls, help calls and emergencies sound as always, and the
    // quiet ends by itself when the office page is open again.
    bool consoleQuiet() const { return conQuietUntil_ && frame_ < conQuietUntil_; }
    int consoleWatchMin() const { return conWatchMin_; }
    // Volume limits ("vollimit MIN MAX", dB, the same on every unit): the volume buttons and "vol" stay inside them, and
    // the speaker never plays outside them, so a room can neither switch its intercom off nor make it too loud.
    float volumeMinDb() const { return volMinDb_; }
    float volumeMaxDb() const { return volMaxDb_; }
    std::string volumeStep(int dir);  // the volume buttons: one step (3 dB) up (+1) or down (-1), kept; returns what to show
    // Emergency sequences ("seq KIND PART on|off", the same on every unit): which parts run in a lockdown, an evacuation
    // and a shelter. The display and the red LED always show the emergency; these parts can be switched off for each kind.
    enum SeqPart : uint8_t { kSeqSound = 1, kSeqCamera = 2, kSeqLight = 4 };  // signal and spoken message; camera shutter; alarm light
    uint8_t seqBits(Emergency e) const { return seqParts_[int(e) & 3]; }
    bool seqOn(SeqPart part) const { return emerg_ != Emergency::None && (seqParts_[int(emerg_)] & part) != 0; }
    uint16_t actingOffice() const;  // the office unit, or its stand-in while the office unit is offline; 0 = none set
    bool urgent() const { return urgent_ && callingOffice_; }
    bool dnd() const { return dndUntil_ != 0; }
    bool silentHelp() const { return silentUntil_ != 0; }
    float quietDb() const { return quietNowDb_; }  // what quiet hours take off the volume right now (0 or negative)
    struct Waiting {
        uint16_t room;
        bool urgent, silent;
        uint32_t since;
        bool byRadio = false;   // heard by radio: the room has no network link (see IntercomLora.cpp)
        uint32_t radioAt = 0;   // ... last heard; taken off the list after 3 minutes without
    };
    std::vector<Waiting> callQueue() const;  // rooms waiting for the office: silent help first, then help, then longest wait
    struct Zone {
        uint8_t n;
        std::string name, rooms;  // rooms: "101-112,201"
    };
    const std::vector<Zone>& zones() const { return zones_; }
    bool inZone(uint16_t zone, uint16_t room) const;
    // LoRa side channel (draft, LoraLink.h): alarms by radio for a person outside. Off until "lora on".
    const LoraLink& lora() const { return lora_; }
    bool emergencyByRadio() const { return emergByRadio_; }
    // The building's radio (LoRa repeater): one unit at a time, chosen from the office's list ("lora repeater").
    bool loraRepeater() const { return loraRepeater_; }
    // The Reticulum relay's own task (main.cpp) calls this every 10 ms; without one, the audio tick does it.
    void loraRelayOwnTask() { lora_.relayOwnTask(true); }
    void loraRelayWork() { lora_.relayWork(); }
    std::string lxmfJson() const;  // the office's LXMF address, for the office page
    uint16_t loraRepeaterRoom() const { return loraRepRoom_; }  // the emergency shown here was heard by radio (no network link)
    // Talkers heard since start, for tests: (unit key, frames played).
    const std::vector<std::pair<uint32_t, uint32_t>>& heard() const { return heard_; }

private:
    struct Talker {
        UnitId id;
        JitterBuffer jb;
        uint32_t lastFrame = 0;
    };

    void logf(const char* fmt, ...);
    void applyParams();
    void applyCodec();
    void startCal(const char* why);
    void setUnit(const UnitId& id);
    void selfTestFrame(const int16_t* mic, int16_t* speaker);
    void finishCal();
    void updateLink();
    void receive();
    void sendStatus();
    void sendReply(const TextPacket& to, const std::string& text);
    std::string sendSigned(const std::string& target, const std::string& cmd);
    void updatePanel();
    Talker* talkerFor(const UnitId& id);
    bool sameGroup(const UnitId& from) const;
    bool isForMe(const AudioHeader& h) const;
    void setCallingOffice(bool on, const char* why);
    void startSound(Sound s);
    void checkSchedule();
    void updateLamps();
    void saveSchedule();
    std::string schedCommand(const std::vector<std::string>& a);
    void refreshPower();
    void event(EventKind k, uint16_t room, const char* fmt, ...);
    void peerEvents(const StatusPacket* old, const StatusPacket& s, bool backOnline);
    void noteTalk(const AudioHeader& h);
    void loadSelfCheck();
    void startSelfTest(bool automatic);
    void checkSelfCheck(bool busy);
    void setEmergency(Emergency e, const char* why);
    void loadFeatures();
    void setSilent(bool on, const char* why);
    void everySecond();
    LoraLink lora_;
    bool emergByRadio_ = false;
    uint32_t loraLinkAt_ = 0;  // the network link came back at this frame while a radio alarm was shown
    std::vector<uint16_t> loraRep_;  // the repeater list, best first (school setting "lorarep")
    bool loraRepeater_ = false;      // this unit is the building's radio now
    uint16_t loraRepRoom_ = 0;       // the building's radio, as far as this unit knows
    uint32_t loraOnNetAt_ = 0;       // this unit last had a network link (a cut-off unit waits before it takes over)
    uint16_t loraRedRoom_ = 0;       // the lockdown here was started by a cut-off room's red button, heard by radio
    struct RadioCall {
        uint16_t room;
        uint8_t flags;
        uint32_t sentAt, closedAt, answeredAt;
    };
    std::vector<RadioCall> radioCalls_;  // the building's radio: cut-off rooms it heard, passed on to the network
    bool loraCutOff() const;
    bool loraSender() const;
    void loadLoraRep();
    unsigned loraRank(uint16_t room) const;
    void loraElect();
    std::string loraCommand(const std::vector<std::string>& a);
    std::string loraRepText() const;
    void loraHeardRoom(uint16_t room, uint8_t flags);
    void applyRadioCall(uint16_t room, uint8_t flags);
    void closeRadioCall(uint16_t room);
    void ringForCall(uint16_t room);
    LoraLink::State loraState() const;
    std::vector<lora::PeopleEntry> loraPeople() const;
    void loraTick();
    // The office's LXMF address (IntercomLora.cpp): short text messages over LoRa to and from staff radios.
    struct LxIn {
        int64_t utc;
        std::string addr, name, text;
        bool verified;
    };
    std::vector<LxIn> lxInbox_;      // an office unit: the last messages written to the office (newest last)
    std::vector<std::string> lxSentLog_;  // ... and what became of the last messages it sent
    uint8_t lxEmerg_ = 0;            // the building's radio: the alarm it last told the contacts about
    bool lxWasSender_ = false;
    std::vector<uint16_t> lxHelp_;   // ... and the rooms whose call for help it told them about
    std::string lxmfCommand(const std::vector<std::string>& a, const std::string& line, CmdSource src);
    std::string lxmfStatus() const;
    std::string lxmfWho(const std::string& addr, const std::string& announced) const;
    int lxmfSend(const std::string& who, const std::string& text, bool urgent, std::string* err);
    void lxmfEvent(const LoraRelay::LxEvent& e);
    void lxmfTook(const std::string& addr, bool verified, const std::string& announced, const std::string& text);
    void lxmfNote(bool fault, const std::string& text);
    void lxmfTick();
    uint8_t features_ = 0;
    uint16_t office_ = 0, office2_ = 0, actingWas_ = 0;
    std::vector<uint16_t> offices_;
    std::vector<std::pair<uint16_t, uint32_t>> officeBoards_;
    uint8_t mismatchWas_ = 0;
    uint16_t siteRev_ = 0, siteHash_ = 0, sitePullRoom_ = 0, sitePullRev_ = 0, sitePullHash_ = 0;
    uint32_t siteSize_ = 0, sitePullTotal_ = 0, sitePullAt_ = 0, siteCacheAt_ = 0, siteGoneAt_ = 0;
    int sitePullTries_ = 0;
    std::string sitePullBuf_, siteCache_;
    void siteSetMeta(uint16_t rev, uint16_t hash, uint32_t size);
    void siteTick();
    void siteAsk();
    RadarParser radarParser_;
    uint8_t radarKind_ = kRadarNone;
    uint32_t radarAt_ = 0, radarSeen_[3] = {0, 0, 0};  // frame + 1; 0 = never
    int16_t radarX_[3] = {0, 0, 0}, radarY_[3] = {0, 0, 0}, radarSpeed_[3] = {0, 0, 0};
    bool radarMove_[3] = {false, false, false};
    uint8_t radarEnergy_ = 0;
    uint32_t radarCountAt_[3] = {0, 0, 0}, radarLastSeen_ = 0, radarOutAt_ = 0;  // frame + 1; 0 = never
    bool radarOutHigh_ = false, radarOutLow_ = false;
    bool radarSerial() const { return radarAt_ && frame_ + 1 - radarAt_ <= uint32_t(5000 / kFrameMs); }
    bool radarPin() const { return radarOutLow_ && radarOutAt_ && frame_ + 1 - radarOutAt_ <= uint32_t(5000 / kFrameMs); }
    void sitePart(const TextPacket& r);
    std::string siteGet(const std::vector<std::string>& a);
    void saveOfficeBoards();
    void learnOfficeBoards();
    uint16_t syncRev_ = 0, syncHash_ = 0;
    size_t syncAt_ = 0;
    uint16_t schoolHash() const;
    void setSyncRev(unsigned long rev);
    void syncTick();
    std::string syncCommand(const std::vector<std::string>& a, const std::string& line);
    bool urgent_ = false;
    uint32_t officeSince_ = 0;                     // frame OFFICE went down (for the long presses)
    uint32_t dndUntil_ = 0;
    uint32_t silentUntil_ = 0, silentTxUntil_ = 0;  // the flag (30 min) and the open microphone (2 min)
    int quietFrom_ = -1, quietTo_ = -1;            // quiet hours, minutes of the day; -1 = not set
    float quietSetDb_ = 0, quietNowDb_ = 0;
    std::vector<Zone> zones_;
    std::vector<Waiting> waiting_;

    std::vector<Event> events_;
    uint32_t eventN_ = 0;
    struct HeardCall {
        UnitId from;
        uint16_t target;
        uint8_t flags;
        uint32_t first, last;
    };
    std::vector<HeardCall> heardCalls_;  // transmissions on the network right now (for the call log)
    bool powerKnown_ = false, wasLow_ = false;
    PowerSource lastSource_ = PowerSource::PoE;
    float volMinDb_ = -40, volMaxDb_ = 12;  // vollimit: the range of the volume buttons and of the speaker
    uint8_t seqParts_[4] = {0, 7, 7, 7};         // seq: SeqPart bits for lockdown, evacuate, shelter (all on unless switched off)
    int conWatchMin_ = 0;        // consolewatch: minutes without the office page before the chirp, 0 = off
    uint32_t conSeen_ = 0, conChirpNext_ = 0, conQuietUntil_ = 0, hushSince_ = 0;
    bool quietDown_ = false;
    void quietConsole(unsigned minutes, const char* how);
    bool conMissing_ = false;
    int selfMin_ = -1;           // nightly self-check: minute of the day, -1 = off
    uint32_t selfDay_ = 0;       // yyyymmdd it last ran
    uint32_t selfRetryAt_ = 0;   // a failed nightly check runs once more at this frame
    bool testAuto_ = false, selfRetried_ = false, audioFault_ = false;
    Emergency emerg_ = Emergency::None;
    uint32_t emergSince_ = 0, emergSoundUntil_ = 0, emergPos_ = 0;
    uint32_t emergQuietPos_ = 0;  // lockdown: samples of the "going silent" message played so far
    int emergTxKind_ = -1;       // -1 = not telling the other units; else the Emergency being sent to all
    uint32_t emergTxNext_ = 0;
    int emergTxCount_ = 0;
    uint32_t camNotedAt_ = 0;
    bool fwChecked_ = false;     // the running firmware was confirmed (or given up on)

    Hal hal_;
    EchoCanceller& aec_;
    IntercomOptions opt_;
    TuneParams params_;
    Calibrator cal_;
    CouplingTest couple_;
    std::vector<CouplingResult> couplings_;      // last coupling test with the doors closed (saved)
    std::vector<CouplingResult> couplingsOpen_;  // ... with the doors open (saved apart)
    bool coupleOpen_ = false;                    // the test running now is a doors-open one
    void finishCouple();
    float coupling(uint16_t room) const;     // dB vs our own speaker, -99 = not heard / unknown
    bool haveCal_ = false;
    uint32_t showResultUntil_ = 0;
    uint32_t comboSince_ = 0;
    Mixer mixer_;
    RoomSetup setup_;
    UnitId unit_;
    std::unique_ptr<AudioEncoder> encoder_;
    uint16_t group_ = 0;       // room group, 0 = this unit's own room number
    uint32_t dupUntil_ = 0;    // another unit with our room number was heard until this frame
    uint32_t restartAt_ = 0;   // "reboot": restart at this frame (0.5 s later, so the reply still goes out)
    bool restartDownload_ = false;
    uint32_t groupTalkUntil_ = 0;  // a unit in our room group was talking until this frame: our speaker stays quiet
    uint32_t dupUid_ = 0;
    uint8_t outFaults_ = 0;    // output switches shut down by a fault (IDiag::outputFaults)
    PowerState power_;         // read every second (I2C on the board), not every frame
    bool ethUp_ = false;
    LinkType link_ = LinkType::None;
    uint32_t frame_ = 0;
    int ethStable_ = 0;
    uint32_t linkLostAt_ = 0;
    bool everLinked_ = false;
    // Wi-Fi: up to four networks in order of preference (portable units), or this unit as the access point
    std::vector<std::pair<std::string, std::string>> wifiNets_;  // name, password
    size_t wifiSlot_ = 0;        // the one in use (index into wifiNets_)
    uint32_t wifiSeenAt_ = 0;    // frame it was last connected, or last switched
    uint32_t wifiLookAt_ = 0;    // frame of the last look for a better network
    bool apOn_ = false;
    void loadWifi();             // from the store, and hand it to the radio
    void pickWifi();             // every frame: move on when the network is gone, back when a better one returns
    bool transmitting_ = false;
    uint16_t seq_ = 0;
    int playing_ = 0;
    uint8_t micLevel_ = 0, sentLevel_ = 0, spkLevel_ = 0;
    char shown_[3] = {0, 0, 0};
    uint8_t shownDots_ = 0xff;
    std::vector<std::unique_ptr<Talker>> talkers_;
    std::vector<Peer> peers_;
    std::vector<Peer> known_;
    std::vector<ReplyLine> replies_;  // last 200 reply lines to commands this unit sent
    uint32_t replyN_ = 0;
    uint64_t sentNonce_ = 0;          // last nonce this unit signed with (web console commands)  // up to 200 units, never pruned (the school status page shows them offline)
    std::vector<std::pair<uint32_t, uint32_t>> heard_;
    uint32_t toneFrames_ = 0;  // test tone frames left ("tone" command)
    static constexpr uint32_t kTalkHeldFrames = 120000 / kFrameMs;  // 2 minutes
    uint32_t muteUntil_ = 0;  // frame the office mute ends; 0 = not muted
    uint32_t talkSince_ = 0;  // frame TALK went down; 0 = not talking
    TalkTarget talkTarget_;
    uint16_t txTarget_ = 0;       // target and flags of the transmission in progress
    uint8_t txFlags_ = kAudioAllCall;
    UnitId callFrom_;             // last unit that called this room
    uint32_t callLast_ = 0;       // frame of its last packet; 0 = no call yet
    bool replied_ = false;        // this room has spoken an answer in this conversation
    bool closing_ = false;        // the office spoke after that answer: the conversation ends when it stops
    bool callAnswered_ = true;    // TALK answered it (until then the call LEDs blink to get attention)
    bool testsOk_ = false;        // running a command inside "tests <password> ..." (password checked)
    uint32_t missedUntil_ = 0;    // missed-call blink runs until this frame (or until a button is pressed)
    uint32_t ringUntil_ = 0;      // "ring": chime every 2 s until this frame or until TALK answers
    uint32_t ofcRingUntil_ = 0, ofcRingNext_ = 0;    // calling the office: this unit rings every 2 s for 10 s
    uint32_t ofcAlertUntil_ = 0, ofcAlertNext_ = 0;  // an office unit: a room is calling (ring, its number blinks, lights flash)
    uint16_t ofcAlertRoom_ = 0;
    Shutter shutter_ = Shutter::Closed;
    int8_t shutterManual_ = -1;                 // "shutter closed|open|flag": held there until "shutter auto"
    bool shutterSent_ = false;
    uint16_t shutterUs_[3] = {600, 1500, 2400};  // pulse widths for closed / open / flag ("shutterus", saved)
    uint32_t helpAlertNext_ = 0;  // an office unit: when an unanswered call for help rings again
    bool redDown_ = false;        // the red button was down on the last frame
    bool emergMine_ = false;      // this unit's red button started the emergency
    bool officeActed_ = true;     // this OFFICE press has done its job (it waits a moment, in case TALK joins it)
    uint32_t talkBtnSince_ = 0;   // TALK down since this frame (it waits a moment too, in case OFFICE joins it)
    uint32_t bothSince_ = 0;      // TALK and OFFICE held together since this frame
    bool bothLatch_ = false;      // ... and until both are let go, neither button does its own job
    bool officeDown_ = false;     // OFFICE was held last frame (a press = one call)
    uint32_t allCallUntil_ = 0;   // an office all-call is playing: room calls wait
    uint8_t lamp_[int(Lamp::Count)] = {0, 0, 0};
    uint32_t rgb_ = 0;
    uint32_t bootT0_ = 0;  // power-up light test running since this frame; 0 = not running
    int bootTestStep(char text[3], uint8_t* dots, uint8_t lamps[], uint32_t* rgb) const;
    uint8_t lampManual_[int(Lamp::Count)] = {255, 255, 255};  // 255 = automatic
    bool soundActive_ = false;      // a chime / timed sound is playing
    Sound sound_ = Sound::Chime;
    uint32_t soundPos_ = 0;
    bool pendingSound_ = false;     // a timed sound waiting for a call to end
    Sound pending_ = Sound::Bell;
    uint32_t pendingSince_ = 0;
    Schedule sched_;
    int64_t setEpoch_ = 0;          // clock set by the "time" command, at frame setFrame_
    uint32_t setFrame_ = 0;
    int64_t lastSchedMinute_ = 0;   // the last minute the schedule was checked for
    bool callingOffice_ = false;
    uint32_t callingSince_ = 0, downSince_ = 0;
    uint32_t volSince_ = 0;  // VOL+ or VOL- down since this frame
    uint32_t talkFrames_ = 0;  // "talk" command: transmit as if TALK were held
    std::vector<int16_t> webBuf_;  // web console talk audio waiting to be sent (up to 1 s)
    TalkTarget webTarget_;         // who web talk goes to (R2: everyone, a room, a floor or a group)
    int webState_ = 0;             // 0 idle, 1 buffering (waits for ~120 ms of audio), 2 sending
    uint32_t webLast_ = 0;         // frame the last web audio arrived
    uint64_t nonceFloor_ = 0;  // ... as it was when this unit started: the least a sender not heard since then must show
    std::map<uint16_t, uint64_t> nonceBy_;  // last accepted command of each sender
    uint64_t lastNonce_ = 0;   // last accepted network command (replay protection)
    int testPhase_ = 0;        // selftest: 0 idle, 1 quiet, 2 tone
    int testCount_ = 0;
    double testQuiet_ = 0, testLoud_ = 0;
    std::string testBoard_, testResult_;
    uint32_t tonePhase_ = 0;
    AudioStats retired_;  // counters of talkers already forgotten
};

}  // namespace ic
