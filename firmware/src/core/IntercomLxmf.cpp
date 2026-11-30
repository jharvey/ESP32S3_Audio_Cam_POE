// The office's LXMF address (DRAFT, not run on a radio yet): short text messages over LoRa between the office and
// staff who carry a T-Deck (RatSpeak) or a phone with Sideband. The radio side is in LoraRelay.h and rns/RnsLxmf.h.
//
// What the school gets:
//  - One address for the office ("lxmf on" on an office unit; "lxmf" shows it). Staff add it as a contact.
//  - Up to 8 contacts ("lxmf add ADDRESS name"). Every one of them is told when an emergency starts, changes or is
//    cleared, and when a room calls for help. The office can also write to one or all of them ("lxmf send").
//  - What they write back is shown on the office units: in the event log and in the office page's list.
//
// The rule that holds for everything heard by radio holds here too: a message is text to read. Nothing written to
// the office's address can start, change or clear an emergency, change a setting or make a unit do anything.
//
// Who does what: the building's radio (IntercomLora.cpp) speaks for the address, because it is the unit placed
// where the radio reaches furthest. An office unit that is not the building's radio hands its messages to it over
// the network ("lxmf tx", signed), and the building's radio hands what it hears to the office units ("lxmf rx").
#include "Intercom.h"

#include <algorithm>
#include <cctype>

namespace ic {

namespace {
constexpr size_t kLxInbox = 20, kLxSentLog = 10, kLxShown = 200;
constexpr uint32_t kLxOldS = 120;  // an alarm older than this is not told again when another unit takes over the radio

// Text that came from outside, made safe to log and to pass on in a command line.
std::string clean(const std::string& s, size_t max) {
    std::string t;
    bool space = false;
    for (unsigned char ch : s) {
        if (ch < 0x20 || ch == 0x7f) ch = ' ';
        if (ch == ' ') {
            space = !t.empty();
            continue;
        }
        if (space) t += ' ';
        space = false;
        t += char(ch);
        if (t.size() >= max) break;
    }
    return t;
}

// The rest of a command line after its first n words.
std::string restAfter(const std::string& line, int n) {
    size_t p = 0;
    for (int i = 0; i < n; i++) {
        while (p < line.size() && std::isspace(static_cast<unsigned char>(line[p]))) p++;
        while (p < line.size() && !std::isspace(static_cast<unsigned char>(line[p]))) p++;
    }
    while (p < line.size() && std::isspace(static_cast<unsigned char>(line[p]))) p++;
    return line.substr(p);
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string json(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            o += '\\';
            o += char(c);
        } else if (c < 0x20) {
            o += ' ';
        } else {
            o += char(c);
        }
    }
    return o + "\"";
}

const char* const kLxUsage =
    "usage: lxmf | lxmf on|off | lxmf name TEXT | lxmf add ADDRESS [NAME] | lxmf remove ADDRESS|NAME\n"
    "       lxmf send NAME|ADDRESS|all TEXT | lxmf test | lxmf announce | lxmf inbox";
}  // namespace

// A contact's name, or what the address calls itself, or the start of the address.
std::string Intercom::lxmfWho(const std::string& addr, const std::string& announced) const {
    for (const lora::LxTo& t : lora_.lxTo())
        if (t.addr == addr && !t.name.empty()) return t.name;
    const std::string shortAddr = addr.substr(0, 8) + "...";
    return announced.empty() ? shortAddr : clean(announced, 24) + " (" + shortAddr + ")";
}

// Queues a message for a contact, an address or all contacts. Returns how many it went to.
int Intercom::lxmfSend(const std::string& who, const std::string& text, bool urgent, std::string* err) {
    if (!lora_.lxOn()) {
        *err = "the office's LXMF address is off (lxmf on)";
        return 0;
    }
    std::vector<std::string> to;
    const std::string w = lower(who);
    if (w == "all") {
        for (const lora::LxTo& t : lora_.lxTo()) to.push_back(t.addr);
        if (to.empty()) *err = "no contacts yet (lxmf add ADDRESS NAME)";
    } else if (lora::lxAddrOk(w)) {
        to.push_back(w);
    } else {
        for (const lora::LxTo& t : lora_.lxTo())
            if (lower(t.name) == w) to.push_back(t.addr);
        if (to.empty()) *err = "no contact called " + who + " (lxmf shows them; or give the 32-digit address)";
    }
    if (to.empty()) return 0;
    int n = 0;
    if (loraSender()) {
        for (const std::string& a : to) n += lora_.lx().lxSend(a, text, urgent) ? 1 : 0;
        if (!n) *err = "too many messages are waiting";
        return n;
    }
    if (link_ == LinkType::None) {
        *err = "this unit has no network link to the building's radio";
        return 0;
    }
    for (const std::string& a : to) {
        const std::string r = sendSigned("all", std::string("lxmf tx ") + (urgent ? "u " : "n ") + a + " " + text);
        if (r.find("sent") == std::string::npos) {
            *err = r;
            return n;
        }
        n++;
    }
    return n;
}

std::string Intercom::lxmfStatus() const {
    const LoraLink::State st = loraState();
    std::string t = lora_.lxStatus(st);
    if (!lora_.lxOn()) return t;
    const std::vector<LoraRelay::LxContact> heard = lora_.relay().lxContacts();
    t += "\n  contacts (they get the alarms):";
    if (lora_.lxTo().empty()) t += " none (lxmf add ADDRESS NAME)";
    for (const lora::LxTo& c : lora_.lxTo()) {
        t += "\n    " + c.addr + "  " + (c.name.empty() ? std::string("(no name)") : c.name);
        if (!st.sender) continue;
        for (const LoraRelay::LxContact& h : heard)
            if (h.addr == c.addr) t += h.heard ? "  - heard on the air" + (h.name.empty() ? std::string() : " as \"" + clean(h.name, 24) + "\"") : "  - NOT HEARD YET (it must announce itself in range once)";
    }
    if (isOffice(unit_.room)) t += "\n  messages received here: " + std::to_string(lxInbox_.size()) + " (lxmf inbox)";
    return t;
}

std::string Intercom::lxmfCommand(const std::vector<std::string>& a, const std::string& line, CmdSource src) {
    if (a.size() == 1) return lxmfStatus();
    const std::string& sub = a[1];
    // Between units, over the network (signed).
    if (sub == "tx" || sub == "rx" || sub == "note" || sub == "ann") {
        if (src != CmdSource::Network) return "lxmf " + sub + " is used between units";
        if (sub == "ann") {
            if (loraSender()) lora_.lx().lxAnnounce();
        } else if (sub == "tx" && a.size() >= 5) {  // from an office unit: send this
            if (loraSender() && lora::lxAddrOk(a[3])) lora_.lx().lxSend(a[3], clean(restAfter(line, 4), lora::kLxMaxText), a[2] == "u");
        } else if (sub == "rx" && a.size() >= 5) {  // from the building's radio: someone wrote to the office
            if (lora::lxAddrOk(a[2])) lxmfTook(a[2], a[3] == "v", "", clean(restAfter(line, 4), kLxShown));
        } else if (sub == "note" && a.size() >= 4) {  // from the building's radio: what became of a message
            if (isOffice(unit_.room)) lxmfNote(a[2] == "f", clean(restAfter(line, 3), 150));
        }
        return "ok";
    }
    if (sub == "inbox" && a.size() == 2) {
        if (lxInbox_.empty()) return "no messages received here" + std::string(isOffice(unit_.room) ? "" : " (they are shown on the office units)");
        std::string t;
        char b[40];
        for (const LxIn& m : lxInbox_) {
            if (m.utc) {
                const LocalTime lt = sched_.local(m.utc);
                snprintf(b, sizeof(b), "%02d-%02d %02d:%02d  ", lt.month, lt.day, lt.hour, lt.minute);
            } else {
                b[0] = 0;
            }
            t += std::string(t.empty() ? "" : "\n") + b + m.name + (m.verified ? "" : " (NOT VERIFIED)") + ": " + m.text;
        }
        return t;
    }
    if (sub == "send" && a.size() >= 4) {
        const std::string text = clean(restAfter(line, 3), 1000);
        if (text.size() > lora::kLxMaxText) return "too long: " + std::to_string(text.size()) + " characters, at most " + std::to_string(lora::kLxMaxText);
        std::string err;
        const int n = lxmfSend(a[2], text, false, &err);
        if (!n) return "not sent: " + err;
        return std::string("on its way to ") + std::to_string(n) + (n == 1 ? " address" : " addresses") + (loraSender() ? "" : " (handed to the building's radio)") +
               "; the event log says when it arrived" + (err.empty() ? "" : "; " + err);
    }
    if (sub == "test" && a.size() == 2) {
        std::string err;
        const int n = lxmfSend("all", "Test message from the school office intercom. No action needed.", false, &err);
        return n ? "test message on its way to " + std::to_string(n) + (n == 1 ? " contact" : " contacts") : "not sent: " + err;
    }
    if (sub == "announce" && a.size() == 2) {
        if (!lora_.lxOn()) return "the office's LXMF address is off (lxmf on)";
        if (loraSender()) {
            lora_.lx().lxAnnounce();
            return "the address is announced within half a minute";
        }
        const std::string r = link_ == LinkType::None ? std::string("no network link") : sendSigned("all", "lxmf ann");
        return r.find("sent") == std::string::npos ? "not asked: " + r : "asked the building's radio to announce the address";
    }
    // School-wide settings: set on an office unit, which sends them to all.
    const bool setting = (sub == "on" || sub == "off") ? a.size() == 2 : (sub == "name" || sub == "add" || sub == "remove") && a.size() >= 3;
    if (!setting) return kLxUsage;
    if (!offices_.empty() && !iAmOffice()) return "set this on an office unit: the office's address and its contacts are the same on every unit (the office sends them to all)";
    if (sub == "on" || sub == "off") {
        hal_.store->saveText("lxmf", sub == "on" ? "on" : "");
    } else if (sub == "name") {
        std::string nm = clean(restAfter(line, 2), 32);
        std::replace(nm.begin(), nm.end(), ';', ',');
        if (nm.empty()) return kLxUsage;
        hal_.store->saveText("lxmf_name", nm);
    } else {
        std::vector<lora::LxTo> list = lora_.lxTo();
        std::string key = lower(a[2]);
        if (key.size() == 34 && key.front() == '<' && key.back() == '>') key = key.substr(1, 32);  // as Sideband shows it
        size_t at = list.size();
        for (size_t i = 0; i < list.size(); i++)
            if (list[i].addr == key || (!list[i].name.empty() && lower(list[i].name) == key)) at = i;
        if (sub == "remove") {
            if (at == list.size()) return "no such contact: " + a[2];
            list.erase(list.begin() + long(at));
        } else {
            if (!lora::lxAddrOk(key)) return "not an LXMF address: 32 digits and letters a-f (the device shows it, often as <...>)";
            std::string nm = clean(restAfter(line, 3), 16);
            std::replace(nm.begin(), nm.end(), ';', ',');
            if (lower(nm) == "all" || lora::lxAddrOk(lower(nm))) return "that name would be mistaken for something else";
            if (at == list.size()) {
                if (list.size() >= lora::kMaxLxTo) return "8 contacts at most: remove one first (lxmf remove NAME)";
                list.push_back(lora::LxTo{key, nm});
            } else {
                list[at].name = nm;
            }
        }
        hal_.store->saveText("lxmf_to", lora::lxToText(list));
    }
    lora_.reload();
    return lxmfStatus();
}

// The building's radio: the office's address has something to tell.
void Intercom::lxmfEvent(const LoraRelay::LxEvent& e) {
    const bool net = link_ != LinkType::None;
    if (e.kind == LoraRelay::LxEvent::Message) {
        const std::string text = clean(e.text, kLxShown);
        if (text.empty()) return;
        lxmfTook(e.peer, e.verified, e.name, text);
        if (net) sendSigned("all", "lxmf rx " + e.peer + (e.verified ? " v " : " u ") + text);
        return;
    }
    const bool failed = e.kind == LoraRelay::LxEvent::Failed;
    std::string m = std::string("radio message ") + (failed ? "NOT delivered to " : "delivered to ") + lxmfWho(e.peer, e.name);
    if (failed) m += " (" + e.why + ")";
    m += ": " + clean(e.text, 40);
    m = clean(m, 150);
    lxmfNote(failed && e.urgent, m);
    if (net) sendSigned("all", std::string("lxmf note ") + (failed && e.urgent ? "f " : "i ") + m);
}

// Someone wrote to the office. It is shown; it never does anything.
void Intercom::lxmfTook(const std::string& addr, bool verified, const std::string& announced, const std::string& text) {
    const std::string who = lxmfWho(addr, announced);
    if (!isOffice(unit_.room) && !loraSender()) return;
    event(EventKind::Info, unit_.room, "radio message from %s%s: %s", who.c_str(), verified ? "" : " (NOT VERIFIED)", text.c_str());
    if (!isOffice(unit_.room)) return;
    if (lxInbox_.size() >= kLxInbox) lxInbox_.erase(lxInbox_.begin());
    lxInbox_.push_back(LxIn{utcNow(), addr, who, text, verified});
    if (iAmOffice() && unit_.room == actingOffice() && !soundActive_ && emerg_ == Emergency::None) startSound(Sound::Chime);
}

void Intercom::lxmfNote(bool fault, const std::string& text) {
    event(fault ? EventKind::Fault : EventKind::Info, unit_.room, "%s", text.c_str());
    if (lxSentLog_.size() >= kLxSentLog) lxSentLog_.erase(lxSentLog_.begin());
    lxSentLog_.push_back(text);
}

// The building's radio tells the contacts about alarms and calls for help.
void Intercom::lxmfTick() {
    if (!lora_.lxOn() || !loraSender()) {
        lxWasSender_ = false;
        return;
    }
    const LoraLink::State st = loraState();
    std::vector<std::pair<uint16_t, bool>> help;  // room, silent
    for (const Waiting& w : callQueue())
        if (w.urgent || w.silent) help.push_back({w.room, w.silent});
    if (!lxWasSender_) {  // just taken over: what is old news is not told again
        lxWasSender_ = true;
        lxEmerg_ = st.emergency && st.emergencyS > kLxOldS ? st.emergency : 0;
        lxHelp_.clear();
        for (const lora::HelpEntry& h : st.help)
            if (h.waitS > kLxOldS) lxHelp_.push_back(h.room);
    }
    char at[16] = "";
    if (const int64_t now = utcNow()) {
        const LocalTime lt = sched_.local(now);
        snprintf(at, sizeof(at), " at %02d:%02d", lt.hour, lt.minute);
    }
    auto tell = [&](const std::string& text) {
        int n = 0;
        for (const lora::LxTo& t : lora_.lxTo()) n += lora_.lx().lxSend(t.addr, text, true) ? 1 : 0;
        if (n) event(EventKind::Info, unit_.room, "radio message to %d contact%s: %s", n, n == 1 ? "" : "s", text.c_str());
    };
    if (st.emergency != lxEmerg_) {
        static const char* const kKind[] = {"", "LOCKDOWN", "EVACUATE", "SHELTER IN PLACE"};
        if (st.emergency >= 1 && st.emergency <= 3) {
            std::string t = std::string(kKind[st.emergency]) + at + ".";
            t += st.origin ? " Red button, room " + std::to_string(st.origin) + "." : " Started by the office.";
            tell(t);
        } else if (lxEmerg_) {
            tell(std::string("ALL CLEAR") + at + ". The emergency is over.");
        }
        lxEmerg_ = st.emergency;
    }
    for (const auto& h : help) {
        if (std::find(lxHelp_.begin(), lxHelp_.end(), h.first) != lxHelp_.end()) continue;
        lxHelp_.push_back(h.first);
        tell("Room " + std::to_string(h.first) + (h.second ? ": SILENT call for help" : ": call for HELP") + at + (h.second ? ". Send someone." : "."));
    }
    for (size_t i = 0; i < lxHelp_.size();) {
        bool still = false;
        for (const auto& h : help) still = still || h.first == lxHelp_[i];
        if (still)
            i++;
        else
            lxHelp_.erase(lxHelp_.begin() + long(i));
    }
}

std::string Intercom::lxmfJson() const {
    const LoraLink::State st = loraState();
    std::string o = std::string("{\"on\":") + (lora_.lxOn() ? "true" : "false") + ",\"addr\":" + json(lora_.relay().lxAddress()) + ",\"name\":" + json(lora_.lxName()) +
                    ",\"radio\":" + (lora_.on() && lora_.fitted() ? "true" : "false") + ",\"speaker\":" + std::to_string(st.sender ? unit_.room : st.repeaterRoom) +
                    ",\"me\":" + (st.sender ? "true" : "false") + ",\"clock\":" + (st.utc ? "true" : "false") + ",\"max\":" + std::to_string(lora::kLxMaxText) + ",\"to\":[";
    const std::vector<LoraRelay::LxContact> heard = lora_.relay().lxContacts();
    bool first = true;
    for (const lora::LxTo& c : lora_.lxTo()) {
        std::string h = "null", as;
        if (st.sender)
            for (const LoraRelay::LxContact& x : heard)
                if (x.addr == c.addr) {
                    h = x.heard ? "true" : "false";
                    as = clean(x.name, 24);
                }
        o += std::string(first ? "" : ",") + "{\"a\":" + json(c.addr) + ",\"n\":" + json(c.name) + ",\"heard\":" + h + ",\"as\":" + json(as) + "}";
        first = false;
    }
    o += "],\"in\":[";
    first = true;
    for (const LxIn& m : lxInbox_) {
        o += std::string(first ? "" : ",") + "{\"t\":" + std::to_string(static_cast<long long>(m.utc)) + ",\"a\":" + json(m.addr) + ",\"n\":" + json(m.name) + ",\"x\":" + json(m.text) +
             ",\"v\":" + (m.verified ? "true" : "false") + "}";
        first = false;
    }
    o += "],\"sent\":[";
    first = true;
    for (const std::string& s : lxSentLog_) {
        o += std::string(first ? "" : ",") + json(s);
        first = false;
    }
    return o + "]}";
}

}  // namespace ic
