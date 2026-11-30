// LoRa side channel (DRAFT): where the intercom meets LoraLink. It tells LoraLink what this unit knows, and it
// writes what LoraLink heard into the event log.
//
// The rule: nothing heard by radio changes a setting, and nothing heard by radio starts, changes or clears an
// emergency on a unit that has a network link. The one case decided here: a unit with NO network link (a mobile
// unit carried outside, or a room cut off from the network) shows an alarm that an office unit sent by radio,
// signed with the network key. That alarm is marked "by radio": the radio's "all clear" ends only such an alarm,
// never one that started any other way.
//
// The building's radio (the repeater). One unit with a radio sends for the whole building; the others listen. The
// office sets a list ("lora repeater 210 112"): the best place first, high up and near an outside wall. The first
// unit on the list that is online with a working radio is the building's radio; when it fails, the next one takes
// over, and when the whole list is down any other unit with a radio does (lowest room number first). Units on the
// network all choose the same one from the status they see. A unit cut off from the network cannot see that: it
// listens for the building's radio's heartbeat (every minute), and only when it has heard none for 3 minutes or more
// (more the further down the list it is) does it take over itself. Whichever building's radio hears a better one on
// the air steps back, so there is one at a time.
//
// A unit cut off from the network sends its own red button and call for help by radio (ROOM). The building's radio
// answers it and passes it on: a red button becomes a lockdown everywhere, a call goes onto every unit's list (and
// rings at the office) as a call "by radio". When the office page closes that call, the building's radio tells the
// room (ANSWER).
#include "Intercom.h"

#include <algorithm>
#include <sstream>

namespace ic {

namespace {
constexpr uint32_t kNoLinkFrames = 10 * 1000 / kFrameMs;    // the link must be gone this long before a radio alarm is shown
constexpr uint32_t kLinkBackFrames = 90 * 1000 / kFrameMs;  // the link is back this long: the office's word over the network counts
constexpr uint32_t kRepHeardFrames = 180 * 1000 / kFrameMs;   // a building's radio heard this recently is there
constexpr uint32_t kTakeoverFrames = 180 * 1000 / kFrameMs;   // a cut-off unit waits this long without one, plus:
constexpr uint32_t kTakeoverStepFrames = 15 * 1000 / kFrameMs;  // ... this per place further down the list
constexpr uint32_t kRadioCallFrames = 180 * 1000 / kFrameMs;  // a call by radio not heard again for this long is dropped
constexpr uint32_t kForwardFrames = 50 * 1000 / kFrameMs;     // the building's radio repeats a call on the network this often
constexpr uint32_t kClosedHoldFrames = 180 * 1000 / kFrameMs; // after the office closed it, the same call is not taken again
constexpr size_t kMaxRepeaters = 8;
}  // namespace

bool Intercom::loraCutOff() const { return link_ == LinkType::None && frame_ - linkLostAt_ >= kNoLinkFrames; }

// Who sends the broadcast messages: with a repeater list, the building's radio; without one, the acting office unit.
// (A stand-in without a network link cannot know whether it is the acting office: it only listens. The main office
// unit sends even when it is cut off.)
bool Intercom::loraSender() const {
    if (!loraRep_.empty()) return loraRepeater_;
    return frame_ > 250 && office_ && actingOffice() == unit_.room && iAmOffice() && (link_ != LinkType::None || unit_.room == office_);
}

void Intercom::loadLoraRep() {
    loraRep_.clear();
    std::stringstream ss(hal_.store->loadText("lorarep"));
    int r = 0;
    while (ss >> r && loraRep_.size() < kMaxRepeaters)
        if (r >= 1 && r <= 999 && std::find(loraRep_.begin(), loraRep_.end(), uint16_t(r)) == loraRep_.end()) loraRep_.push_back(uint16_t(r));
    if (loraRep_.empty()) loraRepeater_ = false;
}

// Lower is better: the place on the list, then every other room by number.
unsigned Intercom::loraRank(uint16_t room) const {
    for (size_t i = 0; i < loraRep_.size(); i++)
        if (loraRep_[i] == room) return unsigned(i);
    return 100u + room;
}

void Intercom::loraElect() {
    if (loraRep_.empty()) {
        loraRepRoom_ = 0;
        return;
    }
    const bool radioOk = lora_.on() && lora_.fitted();
    const unsigned mine = loraRank(unit_.room);
    const bool cut = loraCutOff();
    auto online = [&](uint16_t room) {
        for (const Peer& p : peers_)
            if (p.status.from.room == room) return true;
        return false;
    };
    // The best building's radio heard on the air. On the network, a unit that is online there counts by its status
    // (its radio may have failed since), so only units heard but missing from the network count here.
    uint16_t heardBest = 0;
    uint32_t heardAt = 0;
    for (const auto& kv : lora_.repeatersHeard()) {
        if (kv.first == unit_.room || frame_ - kv.second >= kRepHeardFrames) continue;
        heardAt = std::max(heardAt, kv.second);
        if (!cut && online(kv.first)) continue;
        if (!heardBest || loraRank(kv.first) < loraRank(heardBest)) heardBest = kv.first;
    }
    bool me = false;
    if (!cut) {
        loraOnNetAt_ = frame_;
        uint16_t best = radioOk ? unit_.room : 0;
        for (const Peer& p : peers_)
            if ((p.status.flags2 & kStatus2Lora) && (!best || loraRank(p.status.from.room) < loraRank(best))) best = p.status.from.room;
        // One that is better and on the air, but cut off from the network, stays the building's radio.
        if (heardBest && (!best || loraRank(heardBest) < loraRank(best))) best = heardBest;
        me = radioOk && best == unit_.room;
        loraRepRoom_ = best;
    } else if (radioOk) {
        if (loraRepeater_) {
            me = !(heardBest && loraRank(heardBest) < mine);
        } else {
            const unsigned place = mine < 100 ? mine : unsigned(loraRep_.size()) + (mine - 100) % 64;
            me = frame_ - std::max(heardAt, loraOnNetAt_) >= kTakeoverFrames + place * kTakeoverStepFrames;
        }
        loraRepRoom_ = me ? unit_.room : heardBest ? heardBest : loraRepRoom_;
    }
    if (me != loraRepeater_) {
        loraRepeater_ = me;
        event(EventKind::Info, unit_.room, me ? "room %u is now the building's radio (LoRa repeater)%s" : "room %u is no longer the building's radio%s", unsigned(unit_.room),
              cut ? " (chosen by radio: this unit has no network link)" : "");
    }
}

std::string Intercom::loraRepText() const {
    if (loraRep_.empty()) return "no repeater list: the acting office unit sends by radio (set one on an office unit: lora repeater ROOM ...)";
    std::string t = "repeater list:";
    for (uint16_t r : loraRep_) t += " " + std::to_string(r);
    t += " (the first that is online with a working radio; after them any unit with a radio, lowest room first)\n  the building's radio now: ";
    t += loraRepeater_ ? "THIS UNIT, room " + std::to_string(unit_.room) : loraRepRoom_ ? "room " + std::to_string(loraRepRoom_) : std::string("none (no unit with a working radio seen)");
    return t;
}

std::string Intercom::loraCommand(const std::vector<std::string>& a) {
    const bool school = a.size() >= 2 && (a[1] == "repeater" || a[1] == "relay" ? a.size() >= 3 : (a[1] == "freq" || a[1] == "sf" || a[1] == "bw" || a[1] == "preset") && a.size() == 3);
    if (school && !offices_.empty() && !iAmOffice())
        return "set this on an office unit: the repeater list, relay and radio settings are the same on every unit (the office sends them to all)";
    if (a.size() >= 2 && a[1] == "repeater") {
        if (a.size() == 2) return loraRepText();
        std::string v;
        if (!(a.size() == 3 && a[2] == "off")) {
            if (a.size() > 2 + kMaxRepeaters) return "usage: lora repeater ROOM ... (up to 8, best first) | lora repeater off";
            for (size_t i = 2; i < a.size(); i++) {
                const int r = std::atoi(a[i].c_str());
                if (r < 1 || r > 999) return "usage: lora repeater ROOM ... (up to 8, best first) | lora repeater off";
                v += (v.empty() ? "" : " ") + std::to_string(r);
            }
        }
        hal_.store->saveText("lorarep", v);
        loadLoraRep();
        loraElect();
        return loraRepText();
    }
    return lora_.command(a, loraState());
}

// The building's radio heard a cut-off room (a signed ROOM message).
void Intercom::loraHeardRoom(uint16_t room, uint8_t flags) {
    RadioCall* rc = nullptr;
    for (RadioCall& x : radioCalls_)
        if (x.room == room) rc = &x;
    if (!rc) {
        if (radioCalls_.size() >= 32) radioCalls_.erase(radioCalls_.begin());
        radioCalls_.push_back(RadioCall{room, 0, 0, 0, 0});
        rc = &radioCalls_.back();
    }
    const uint8_t callBits = lora::kRoomCalling | lora::kRoomUrgent | lora::kRoomSilent;
    uint8_t call = flags & callBits;
    if (rc->closedAt && frame_ - rc->closedAt < kClosedHoldFrames && (call & (lora::kRoomCalling | lora::kRoomSilent))) {
        // The office closed this call, and the room has not heard so yet: tell it again (twice a minute at most).
        if (!rc->answeredAt || frame_ - rc->answeredAt >= 30 * 1000 / kFrameMs) {
            lora_.answer(room, lora::kAnswerClosed);
            rc->answeredAt = frame_ ? frame_ : 1;
        }
        call = 0;
    } else if (!(call & (lora::kRoomCalling | lora::kRoomSilent))) {
        rc->closedAt = 0;
    }
    if ((flags & lora::kRoomRed) && feature(kFeatLockdown) && emerg_ == Emergency::None) {
        char why[64];
        snprintf(why, sizeof(why), "the red button in room %u, heard by radio", unsigned(room));
        loraRedRoom_ = room;
        setEmergency(Emergency::Lockdown, why);
        if (link_ != LinkType::None) logf("%s", command("emergency lockdown all").c_str());
    }
    applyRadioCall(room, call);
    if (link_ != LinkType::None && (call != rc->flags || (call && frame_ - rc->sentAt >= kForwardFrames))) {
        sendSigned("all", "radiocall " + std::to_string(room) + " " + std::to_string(call));
        rc->sentAt = frame_;
    }
    rc->flags = call;
}

// A cut-off room's call, from the radio (here) or from the building's radio (over the network): onto the list.
void Intercom::applyRadioCall(uint16_t room, uint8_t flags) {
    const bool wants = (flags & (lora::kRoomCalling | lora::kRoomSilent)) != 0;
    size_t w = 0;
    while (w < waiting_.size() && waiting_[w].room != room) w++;
    if (wants && w == waiting_.size()) {
        if (waiting_.size() >= 64) return;
        Waiting nw{room, (flags & lora::kRoomUrgent) != 0, (flags & lora::kRoomSilent) != 0, frame_};
        nw.byRadio = true;
        nw.radioAt = frame_;
        waiting_.push_back(nw);
        event(nw.urgent || nw.silent ? EventKind::Fault : EventKind::Info, room, "room %u: %s BY RADIO (it has no network link%s)", unsigned(room),
              nw.silent ? "SILENT HELP CALL" : nw.urgent ? "CALL FOR HELP" : "call for the office", nw.silent ? "; its microphone cannot be heard: send someone" : "; it cannot be heard or answered by voice");
        ringForCall(room);
    } else if (w < waiting_.size() && waiting_[w].byRadio) {
        if (!wants) {
            event(EventKind::Info, room, "room %u: its call by radio is over", unsigned(room));
            waiting_.erase(waiting_.begin() + long(w));
        } else {
            waiting_[w].urgent = (flags & lora::kRoomUrgent) != 0;
            waiting_[w].silent = (flags & lora::kRoomSilent) != 0;
            waiting_[w].radioAt = frame_;
        }
    }
}

// The office closed a call that came by radio. The building's radio tells the room.
void Intercom::closeRadioCall(uint16_t room) {
    for (size_t w = 0; w < waiting_.size(); w++)
        if (waiting_[w].room == room && waiting_[w].byRadio) {
            waiting_.erase(waiting_.begin() + long(w));
            break;
        }
    if (!loraSender()) return;
    RadioCall* rc = nullptr;
    for (RadioCall& x : radioCalls_)
        if (x.room == room) rc = &x;
    if (!rc) {
        if (radioCalls_.size() >= 32) radioCalls_.erase(radioCalls_.begin());
        radioCalls_.push_back(RadioCall{room, 0, 0, 0, 0});
        rc = &radioCalls_.back();
    }
    rc->closedAt = frame_ ? frame_ : 1;
    rc->answeredAt = frame_ ? frame_ : 1;
    rc->flags = 0;
    lora_.answer(room, lora::kAnswerClosed);
}

LoraLink::State Intercom::loraState() const {
    LoraLink::State st;
    st.frame = frame_;
    st.room = unit_.room;
    st.linkUp = link_ != LinkType::None;
    st.sender = loraSender();
    st.repeaterMode = !loraRep_.empty();
    st.repeaterRoom = loraRepRoom_;
    st.cutOff = loraCutOff();
    if (callingOffice_ || silentHelp()) st.mine |= callingOffice_ ? lora::kRoomCalling : 0;
    if (callingOffice_ && urgent_) st.mine |= lora::kRoomUrgent;
    if (silentHelp()) st.mine |= lora::kRoomSilent;
    if (emergMine_ && emerg_ != Emergency::None) st.mine |= lora::kRoomRed;
    {
        const uint8_t n = people();
        const uint8_t code = !n ? lora::kPeopleEmpty : radar().kind == kRadarPresence ? lora::kPeopleSomeone : uint8_t(std::min<int>(n, lora::kPeopleThreePlus));
        st.minePeople = uint8_t(code | (n ? 0 : lora::quietCode(radarQuietMin())) << 3);
    }
    if (emerg_ != Emergency::None && !emergByRadio_) {  // an alarm heard by radio is not sent on
        st.emergency = uint8_t(emerg_);
        st.emergencyS = (frame_ - emergSince_) * kFrameMs / 1000;
        if (emergMine_) st.origin = unit_.room;
        else if (loraRedRoom_) st.origin = loraRedRoom_;
        else
            for (const Peer& p : peers_)
                if (p.status.emergency && (p.status.flags2 & kStatus2Red)) st.origin = p.status.from.room;
    }
    for (const Waiting& w : callQueue()) {  // a plain call (a question) is not worth the radio
        if (!w.urgent && !w.silent) continue;
        lora::HelpEntry h;
        h.room = w.room;
        h.urgent = w.urgent;
        h.silent = w.silent;
        h.waitS = uint16_t(std::min<uint32_t>((frame_ - w.since) * kFrameMs / 1000, 65535));
        st.help.push_back(h);
    }
    st.online = uint8_t(std::min<size_t>(peers_.size() + 1, 255));
    st.offline = uint8_t(std::min<size_t>(known_.size() > peers_.size() ? known_.size() - peers_.size() : 0, 255));
    st.power = power_.source == PowerSource::Battery ? 1 : 0;
    st.battery = power_.hasBattery ? power_.batteryPct : 255;
    st.uptimeS = frame_ * kFrameMs / 1000;
    st.utc = utcNow();
    return st;
}

// Every room with a people sensor, as the "people" command lists them: several units in one room count once.
std::vector<lora::PeopleEntry> Intercom::loraPeople() const {
    struct Row {
        uint16_t room;
        uint8_t kind, n, quiet;
    };
    std::vector<Row> rows;
    auto add = [&](uint16_t room, uint8_t kind, uint8_t n, uint8_t quiet) {
        if (!kind) return;
        for (Row& r : rows)
            if (r.room == room) {
                if (n > r.n) r.n = n;
                if (kind > r.kind) r.kind = kind;
                if (quiet < r.quiet) r.quiet = quiet;
                return;
            }
        rows.push_back({room, kind, n, quiet});
    };
    add(group(), radar().kind, people(), radarQuietMin());
    for (const Peer& p : peers_) add(p.status.group ? p.status.group : p.status.from.room, p.status.radarKind, p.status.radarPeople, p.status.radarQuietMin);
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.room < b.room; });
    std::vector<lora::PeopleEntry> out;
    for (const Row& r : rows) {
        lora::PeopleEntry e;
        e.room = r.room;
        e.code = !r.n ? lora::kPeopleEmpty : r.kind == kRadarPresence ? lora::kPeopleSomeone : uint8_t(std::min<int>(r.n, lora::kPeopleThreePlus));
        e.quiet = r.n ? 0 : lora::quietCode(r.quiet);
        out.push_back(e);
    }
    return out;
}

void Intercom::loraTick() {
    // Calls by radio that were not heard again (the building's radio repeats them every minute) leave the list.
    for (size_t i = 0; i < waiting_.size();) {
        if (waiting_[i].byRadio && frame_ - waiting_[i].radioAt >= kRadioCallFrames) {
            event(EventKind::Info, waiting_[i].room, "room %u: its call by radio was not heard again for 3 minutes: taken off the list", unsigned(waiting_[i].room));
            waiting_.erase(waiting_.begin() + long(i));
        } else {
            i++;
        }
    }
    if (emerg_ == Emergency::None) loraRedRoom_ = 0;
    if (!lora_.on()) {
        loraRepeater_ = false;
        return;
    }
    if (emerg_ == Emergency::None) emergByRadio_ = false;
    loraElect();
    std::vector<LoraLink::Note> notes;
    lora_.tick(loraState(), &notes);
    for (const LoraLink::Note& n : notes) {
        if (n.lx) {
            lxmfEvent(n.lxEvent);
            continue;
        }
        if (!n.text.empty()) event(n.fault ? EventKind::Fault : EventKind::Info, n.room, "%s", n.text.c_str());
        if (n.call) loraHeardRoom(n.callRoom, n.callFlags);
        if (n.answer == lora::kAnswerClosed && (callingOffice_ || silentHelp())) {
            event(EventKind::Info, unit_.room, "room %u: the office closed this room's call (heard by radio): help is on the way", unsigned(unit_.room));
            command("callofc off");
        }
        const bool noLink = link_ == LinkType::None && frame_ - linkLostAt_ >= kNoLinkFrames;
        // A call for help heard outside: one chime. TODO(LoRa): ring and blink like a call on the office unit.
        if (n.chime && noLink && !soundActive_ && emerg_ == Emergency::None) startSound(Sound::Chime);
        if (n.alarm < 0) continue;
        // A signed EMERGENCY message. It is shown only without a network link, and only from an office unit or from
        // the building's radio (heard saying so in a signed heartbeat).
        const auto rep = lora_.repeatersHeard().find(n.from);
        const bool fromRep = rep != lora_.repeatersHeard().end() && frame_ - rep->second < kRepHeardFrames;
        if (!noLink || !(isOffice(n.from) || fromRep)) continue;
        if (n.alarm >= 1 && n.alarm <= 3) {
            if (emerg_ == Emergency::None || (emergByRadio_ && int(emerg_) != n.alarm)) {
                setEmergency(Emergency(n.alarm), "heard by radio, no network link");
                emergByRadio_ = true;
            }
        } else if (n.alarm == 0 && emergByRadio_ && emerg_ != Emergency::None) {
            setEmergency(Emergency::None, "all clear heard by radio");
            emergByRadio_ = false;
        }
    }
    lxmfTick();
    // The network link is back: from now on the office's word over the network counts.
    if (emergByRadio_ && link_ != LinkType::None) {
        if (!loraLinkAt_) loraLinkAt_ = frame_ ? frame_ : 1;
        if (frame_ - loraLinkAt_ >= kLinkBackFrames) {
            const uint16_t act = actingOffice();
            for (const Peer& p : peers_) {
                if (p.status.from.room != act) continue;
                emergByRadio_ = false;
                if (!p.status.emergency) setEmergency(Emergency::None, "the office shows no emergency");
                break;
            }
        }
    } else {
        loraLinkAt_ = 0;
    }
}

}  // namespace ic
