#include "ConsoleWindow.h"
#include "Radar.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QTextStream>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QUdpSocket>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

#include "Auth.h"

namespace {
const QHostAddress kGroup(QString::fromLatin1(ic::kMulticastGroup));
constexpr qint64 kOfflineMs = ic::kPeerTimeoutFrames * ic::kFrameMs;  // 3.5 s without status
constexpr qint64 kTalkerIdleMs = 1000;

QString unitName(const ic::UnitId& id) {
    char u[8];
    ic::formatUnit(id, u);
    return QString::fromLatin1(u);
}
QString unitIp(const ic::UnitId& id) {
    char ip[16];
    ic::formatIp(id, ip);
    return QString::fromLatin1(ip);
}
QString duration(qint64 s) {
    if (s >= 3600) return QString("%1 h %2 min").arg(s / 3600).arg(s % 3600 / 60);
    if (s >= 60) return QString("%1 min").arg(s / 60);
    return QString("%1 s").arg(s);
}
}  // namespace

ConsoleWindow::ConsoleWindow(const ConsoleOptions& opt) : opt_(opt), voice_(120.0f, 7, -20.0f) {
    setWindowTitle("Intercom office console");

    auto* central = new QWidget;
    auto* root = new QVBoxLayout(central);

    summary_ = new QLabel;
    summary_->setStyleSheet("font-size:15px;font-weight:600");
    root->addWidget(summary_);

    table_ = new QTableWidget(0, 7);
    table_->setHorizontalHeaderLabels({"Unit", "IP", "State", "People", "Link", "Power", "Up", "Last heard"});
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSortingEnabled(false);
    root->addWidget(table_, 3);

    // Talk.
    auto* talkBox = new QGroupBox("Talk (hold the button)");
    auto* tl = new QHBoxLayout(talkBox);
    allBtn_ = new QPushButton("All-call");
    roomBtn_ = new QPushButton("Call selected room");
    floorBtn_ = new QPushButton("Call its floor");
    roomBtn_->setToolTip("Only that room hears you (every unit of a room group, e.g. the gym); it hears a chime first and can answer");
    floorBtn_->setToolTip("Every room on the selected room's floor (214 -> floor 2)");
    auto* ringBtn = new QPushButton("Ring selected room");
    ringBtn->setToolTip("No audio: the room chimes every 2 s and blinks for 10 s; the teacher answers with TALK or OFFICE");
    ringBtn->setMinimumHeight(44);
    for (QPushButton* b : {allBtn_, roomBtn_, floorBtn_}) b->setMinimumHeight(44);
    allBtn_->setStyleSheet("font-weight:600");
    micSrc_ = new QComboBox;
    micSrc_->addItems({"PC microphone", "Test voice"});
    micSrc_->setCurrentIndex(opt_.testVoice ? 1 : 0);
    listen_ = new QCheckBox("Play units on the PC speakers");
    listen_->setChecked(true);
    talkState_ = new QLabel;
    tl->addWidget(allBtn_);
    tl->addWidget(roomBtn_);
    tl->addWidget(floorBtn_);
    tl->addWidget(ringBtn);
    tl->addWidget(new QLabel("Mic:"));
    tl->addWidget(micSrc_);
    tl->addWidget(listen_);
    tl->addWidget(talkState_, 1);
    root->addWidget(talkBox);

    // Call history: newest first. Saved to intercom-calls.csv next to the program.
    auto* callsBox = new QGroupBox("Calls (newest first; missed calls in red)");
    auto* cbl = new QVBoxLayout(callsBox);
    callsTable_ = new QTableWidget(0, 4);
    callsTable_->setHorizontalHeaderLabels({"Time", "From", "To", "Result"});
    callsTable_->horizontalHeader()->setStretchLastSection(true);
    callsTable_->verticalHeader()->hide();
    callsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    callsTable_->setSelectionMode(QAbstractItemView::NoSelection);
    callsTable_->setMaximumHeight(140);
    cbl->addWidget(callsTable_);
    root->addWidget(callsBox);
    connect(allBtn_, &QPushButton::pressed, this, [this] { startTalk(kTalkAll); });
    connect(roomBtn_, &QPushButton::pressed, this, [this] { startTalk(kTalkRoom); });
    connect(floorBtn_, &QPushButton::pressed, this, [this] { startTalk(kTalkFloor); });
    connect(ringBtn, &QPushButton::clicked, this, [this] {
        QString u = selectedUnit();
        if (u.isEmpty()) return appendLog("select a room first");
        sendText(u, "ring");
        appendLog("ringing " + u + " for 10 s: it answers with TALK or OFFICE");
    });
    for (QPushButton* b : {allBtn_, roomBtn_, floorBtn_}) connect(b, &QPushButton::released, this, &ConsoleWindow::stopTalk);
    connect(listen_, &QCheckBox::toggled, this, [this](bool on) {
        if (on && !out_.isOpen() && !out_.open()) appendLog("no PC speaker available");
        if (!on) out_.close();
    });

    // Commands.
    auto* cmdBox = new QGroupBox("Commands (same as the USB console; \"help\" lists them)");
    auto* cl = new QVBoxLayout(cmdBox);
    auto* row = new QHBoxLayout;
    target_ = new QComboBox;
    target_->addItems({"selected unit", "selected room", "all units"});
    cmd_ = new QLineEdit;
    cmd_->setPlaceholderText("stats");
    auto* send = new QPushButton("Send");
    auto* web = new QPushButton("Open web page");
    auto* mute = new QPushButton("Mute TALK 15 min");
    auto* unmute = new QPushButton("Unmute");
    auto* coupleBtn = new QPushButton("Coupling test: doors closed");
    auto* coupleOpenBtn = new QPushButton("... doors open");
    coupleOpenBtn->setToolTip("The same test with the classroom doors open: kept as a second result; rooms play each other "
                              "quieter by the louder of the two (room groups come from the doors-closed test)");
    coupleBtn->setToolTip("Every unit plays a short sweep in turn while the others listen (about 1 s per unit; rooms must be quiet). "
                          "Units in one room (the gym) group themselves; rooms that hear each other through a wall play each other a little quieter.");
    mute->setToolTip("Stops the selected unit's TALK (stuck button, misuse); it still hears everyone");
    key_ = new QLineEdit(opt_.key);
    key_->setEchoMode(QLineEdit::Password);
    key_->setPlaceholderText("network key");
    key_->setMaximumWidth(180);
    row->addWidget(target_);
    row->addWidget(cmd_, 1);
    row->addWidget(send);
    row->addWidget(new QLabel("Key:"));
    row->addWidget(key_);
    row->addWidget(web);
    row->addWidget(mute);
    row->addWidget(unmute);
    row->addWidget(coupleBtn);
    row->addWidget(coupleOpenBtn);
    cl->addLayout(row);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(2000);
    log_->setFont(QFont("Consolas", 9));
    cl->addWidget(log_);
    root->addWidget(cmdBox, 2);
    connect(send, &QPushButton::clicked, this, &ConsoleWindow::sendCommand);
    connect(cmd_, &QLineEdit::returnPressed, this, &ConsoleWindow::sendCommand);
    auto muteSel = [this](const QString& c) {
        QString u = selectedUnit();
        if (u.isEmpty()) return appendLog("select a unit first");
        sendText(u, c);
    };
    connect(mute, &QPushButton::clicked, this, [muteSel] { muteSel("mute 15"); });
    connect(unmute, &QPushButton::clicked, this, [muteSel] { muteSel("mute off"); });
    auto couple = [this](bool open) {
        QStringList rooms;
        qint64 now = clock_.elapsed();
        QList<UnitRow> rows = units_.values();
        std::sort(rows.begin(), rows.end(), [](const UnitRow& a, const UnitRow& b) { return a.status.from.room < b.status.from.room; });
        for (const UnitRow& u : rows)
            if (u.lastSeen >= 0 && now - u.lastSeen <= kOfflineMs) rooms << QString::number(u.status.from.room);
        if (rooms.size() < 2) return appendLog("coupling test: needs at least two units online");
        appendLog(QString("coupling test, doors %1: %2 units, about %3 s. Keep the rooms quiet.").arg(open ? "open" : "closed").arg(rooms.size()).arg(rooms.size() + 1));
        sendText("all", "couple run 1 auto " + rooms.join(',') + (open ? " open" : " closed"));
        QTimer::singleShot(int((rooms.size() + 3) * 1000), this, [this] { sendText("all", "couple"); });
    };
    connect(coupleBtn, &QPushButton::clicked, this, [couple] { couple(false); });
    connect(coupleOpenBtn, &QPushButton::clicked, this, [couple] { couple(true); });
    connect(web, &QPushButton::clicked, this, [this] {
        QString u = selectedUnit();
        if (u.isEmpty()) return appendLog("select a unit first");
        ic::UnitId id;
        ic::parseTarget(u.toStdString(), &id.room, &id.sub);
        if (id.sub == ic::kTargetAnySub) id.sub = 0;
        QDesktopServices::openUrl(QUrl("http://" + unitIp(id) + "/"));
    });

    setCentralWidget(central);
    resize(980, 720);

    for (const QString& r : opt_.rooms) {
        ic::UnitId id;
        if (!ic::parseTarget(r.trimmed().toStdString(), &id.room, &id.sub) || id.room == ic::kTargetAllRooms) continue;
        if (id.sub == ic::kTargetAnySub) id.sub = 0;
        UnitRow u;
        u.status.from = id;
        u.expected = true;
        units_[id.key()] = u;
    }

    sock_ = new QUdpSocket(this);
    if (!sock_->bind(QHostAddress::AnyIPv4, ic::kAudioPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
        appendLog("UDP bind failed: " + sock_->errorString());
    sock_->setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
    sock_->setSocketOption(QAbstractSocket::MulticastLoopbackOption, 1);
    if (!sock_->joinMulticastGroup(kGroup)) appendLog("multicast join failed: " + sock_->errorString());
    if (listen_->isChecked() && !out_.open()) appendLog("no PC speaker available");
    if (opt_.key.isEmpty()) appendLog("No network key yet: enter the key the units were set up with (\"netkey\" on USB) to send commands.");

    clock_.start();
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &ConsoleWindow::tick);
    timer_.start(5);
    refreshTable();
}

ConsoleWindow::~ConsoleWindow() = default;

void ConsoleWindow::appendLog(const QString& line) {
    log_->appendPlainText(QTime::currentTime().toString("HH:mm:ss  ") + line);
}

QString ConsoleWindow::selectedUnit() const {
    auto sel = table_->selectedItems();
    if (sel.isEmpty()) return QString();
    return table_->item(sel.first()->row(), 0)->text();
}

void ConsoleWindow::startTalk(int kind) {
    QString what = "everyone";
    talkTarget_ = 0;
    talkFlags_ = ic::kAudioAllCall;
    if (kind != kTalkAll) {
        QString u = selectedUnit();
        if (u.isEmpty()) return appendLog("select a room in the table first");
        ic::UnitId id;
        ic::parseTarget(u.toStdString(), &id.room, &id.sub);
        if (id.sub == ic::kTargetAnySub) id.sub = 0;
        uint16_t group = units_.contains(id.key()) ? units_[id.key()].status.group : 0;
        if (kind == kTalkFloor) {
            talkTarget_ = uint16_t(id.room / 100);
            talkFlags_ = ic::kAudioFloor;
            what = QString("floor %1").arg(talkTarget_);
        } else if (group) {  // a room with several units (the gym): call all of them
            talkTarget_ = group;
            talkFlags_ = ic::kAudioGroupCall;
            what = QString("room group %1").arg(group);
        } else {
            talkTarget_ = id.room;
            talkFlags_ = 0;
            what = QString("room %1").arg(id.room);
        }
    }
    if (micSrc_->currentIndex() == 0 && !in_.isOpen() && !in_.open()) {
        appendLog("no PC microphone: using the test voice");
        micSrc_->setCurrentIndex(1);
    }
    talking_ = true;
    if (kind != kTalkAll) {  // a call: history, and it answers any room in its reach that is calling the office
        officeCall_ = addCall("office", what, false);
        CallRec& oc = calls_[officeCall_];
        if (talkFlags_ & ic::kAudioFloor) oc.floor = talkTarget_;
        else if (talkFlags_ & ic::kAudioGroupCall) oc.group = talkTarget_;
        else oc.room = talkTarget_;
        for (auto it = roomCallOpen_.begin(); it != roomCallOpen_.end();) {
            ic::UnitId u;
            u.room = uint16_t(it.key() >> 8);
            if (officeCallReaches(calls_[officeCall_], u)) {
                CallRec& rc = calls_[it.value()];
                finishCall(it.value(), QString("answered by the office after %1 s").arg((clock_.elapsed() - rc.startMs) / 1000));
                it = roomCallOpen_.erase(it);
            } else {
                ++it;
            }
        }
    }
    talkState_->setText(kind == kTalkAll ? QString("TALKING to everyone")
                                         : QString("CALLING %1 (it hears a chime first; it can answer for 10 s)").arg(what));
    talkState_->setStyleSheet("color:#c62828;font-weight:600");
}

void ConsoleWindow::stopTalk() {
    talking_ = false;
    talkState_->clear();
    if (officeCall_ >= 0 && calls_[officeCall_].endMs < 0) {
        calls_[officeCall_].endMs = clock_.elapsed();
        showCall(officeCall_);
    }
}

// ---- call history ----------------------------------------------------------------------------
int ConsoleWindow::addCall(const QString& from, const QString& to, bool roomCall) {
    CallRec c;
    c.when = QDateTime::currentDateTime();
    c.from = from;
    c.to = to;
    c.roomCall = roomCall;
    c.startMs = clock_.elapsed();
    c.result = roomCall ? "calling..." : "talking...";
    calls_.push_back(c);
    callsTable_->insertRow(0);
    showCall(calls_.size() - 1);
    return calls_.size() - 1;
}

void ConsoleWindow::showCall(int i) {
    const CallRec& c = calls_[i];
    int row = calls_.size() - 1 - i;  // newest on top
    QString res = c.result;
    if (!c.done && c.endMs >= 0 && !c.roomCall) res = QString("%1 s, waiting for an answer").arg((c.endMs - c.startMs + 500) / 1000);
    QStringList cells = {c.when.toString("ddd hh:mm:ss"), c.from, c.to, res};
    bool missed = c.done && c.roomCall && c.result.startsWith("MISSED");
    for (int col = 0; col < 4; col++) {
        QTableWidgetItem* it = callsTable_->item(row, col);
        if (!it) callsTable_->setItem(row, col, it = new QTableWidgetItem);
        it->setText(cells[col]);
        it->setBackground(missed ? QBrush(QColor(255, 160, 160)) : QBrush());
        it->setForeground(missed ? QBrush(Qt::black) : QBrush());
    }
}

void ConsoleWindow::finishCall(int i, const QString& result) {
    CallRec& c = calls_[i];
    if (c.done) return;
    c.done = true;
    c.result = result;
    if (c.endMs < 0) c.endMs = clock_.elapsed();
    if (c.roomCall && result.startsWith("MISSED")) missed_++;
    showCall(i);
    QFile f(QCoreApplication::applicationDirPath() + "/intercom-calls.csv");
    bool fresh = !f.exists();
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&f);
        if (fresh) out << "start,from,to,seconds,result\n";
        out << c.when.toString(Qt::ISODate) << "," << c.from << "," << c.to << "," << (c.endMs - c.startMs) / 1000 << ","
            << QString(c.result).replace(',', ';') << "\n";
    }
}

bool ConsoleWindow::officeCallReaches(const CallRec& c, const ic::UnitId& u) const {
    if (c.room) return u.room == c.room;
    if (c.floor) return u.room / 100 == c.floor;
    if (c.group) {
        quint32 k = u.key();
        uint16_t g = units_.contains(k) ? units_[k].status.group : 0;
        return u.room == c.group || g == c.group;
    }
    return false;
}

void ConsoleWindow::tick() {
    receive();
    qint64 now = clock_.elapsed();
    qint64 due = now / ic::kFrameMs;
    if (due - framesRun_ > 10) framesRun_ = due - 1;  // window was blocked: don't burst
    while (framesRun_ < due) {
        framesRun_++;
        frame();
    }
    if (framesRun_ % 25 == 0) {
        refreshTable();
        // an office call nobody answered within 10 s of the end; a room calling the office for over 5 min
        if (officeCall_ >= 0 && !calls_[officeCall_].done && calls_[officeCall_].endMs >= 0 && now - calls_[officeCall_].endMs > 10000)
            finishCall(officeCall_, QString("no answer (%1 s call)").arg((calls_[officeCall_].endMs - calls_[officeCall_].startMs + 500) / 1000));
        else if (officeCall_ >= 0 && !calls_[officeCall_].done)
            showCall(officeCall_);
    }

    double t = now / 1000.0;
    if (opt_.autoTalkAt >= 0) {
        if (!talking_ && t >= opt_.autoTalkAt && t < opt_.autoTalkAt + opt_.autoTalkFor) {
            if (opt_.autoTalkTarget != "all") {
                for (int r = 0; r < table_->rowCount(); r++)
                    if (table_->item(r, 0)->text() == opt_.autoTalkTarget) table_->selectRow(r);
            }
            startTalk(opt_.autoTalkTarget == "all" ? kTalkAll : kTalkRoom);
        } else if (talking_ && t >= opt_.autoTalkAt + opt_.autoTalkFor) {
            stopTalk();
            opt_.autoTalkAt = -1;
        }
    }
    // Time source for units without NTP (timed events): 3 s after start, then every 10 minutes.
    if (t >= nextTimeSync_ && !key_->text().isEmpty()) {
        nextTimeSync_ = t + 600.0;
        sendText("all", QString("time %1").arg(QDateTime::currentSecsSinceEpoch()));
    }
    if (!opt_.autoCommand.isEmpty() && t >= 2.0) {
        sendText(opt_.autoCommand.section(' ', 0, 0), opt_.autoCommand.section(' ', 1));
        opt_.autoCommand.clear();
    }
    if (opt_.quitAfter >= 0 && t >= opt_.quitAfter) {
        if (!opt_.shot.isEmpty()) grab().save(opt_.shot);
        opt_.quitAfter = -1;
        QApplication::quit();
    }
}

void ConsoleWindow::frame() {
    // Send: one frame of the office mic while a talk button is held.
    if (talking_) {
        int16_t pcm[ic::kFrameSamples];
        bool got = micSrc_->currentIndex() == 0 && in_.isOpen() && in_.read(pcm);
        if (!got) {
            if (micSrc_->currentIndex() == 1) voice_.render(pcm, ic::kFrameSamples);
            else std::memset(pcm, 0, sizeof(pcm));
        }
        ic::AudioHeader h;
        h.from = {0, 0};  // room 0 = office console
        h.flags = uint8_t(talkFlags_ | ic::kAudioFromConsole);
        h.target = talkTarget_;
        h.seq = seq_++;
        h.level = ic::frameLevel(pcm, ic::kFrameSamples);
        uint8_t buf[ic::kMaxPacketBytes];
        size_t n = ic::encodeAudio(h, pcm, buf);
        sock_->writeDatagram(reinterpret_cast<const char*>(buf), qint64(n), kGroup, ic::kAudioPort);
    } else if (in_.isOpen()) {
        int16_t drop[ic::kFrameSamples];
        while (in_.read(drop)) {
        }
    }

    // Play: mix every unit that's talking.
    int16_t frames[16][ic::kFrameSamples];
    ic::MixInput mix[16];
    int n = 0;
    qint64 now = clock_.elapsed();
    for (auto it = talkers_.begin(); it != talkers_.end();) {
        Talker& t = **it;
        uint8_t lvl;
        if (n < 16 && t.jb.pop(frames[n], &lvl)) {
            mix[n].pcm = frames[n];
            mix[n].level = lvl;
            n++;
        }
        if (!t.jb.playing() && now - t.lastPacket > kTalkerIdleMs) it = talkers_.erase(it);
        else ++it;
    }
    if (n && out_.isOpen()) {
        int16_t spk[ic::kFrameSamples];
        mixer_.mix(mix, n, 1.0f, spk);
        out_.write(spk);
    }
}

void ConsoleWindow::receive() {
    uint8_t buf[ic::kMaxPacketBytes + 16];
    int16_t pcm[ic::kFrameSamples];
    while (sock_->hasPendingDatagrams()) {
        qint64 len = sock_->readDatagram(reinterpret_cast<char*>(buf), sizeof(buf));
        if (len <= 0) continue;
        bool ok;
        ic::PacketType type = ic::peekType(buf, size_t(len), &ok);
        if (!ok) continue;
        if (type == ic::PacketType::Status) {
            ic::StatusPacket s;
            if (!ic::decodeStatus(buf, size_t(len), &s)) continue;
            UnitRow& u = units_[s.from.key()];
            qint64 nowMs = clock_.elapsed();
            bool live = u.lastSeen >= 0 && nowMs - u.lastSeen <= kOfflineMs;
            if (live && s.unitUid && u.status.unitUid && s.unitUid != u.status.unitUid) {
                // Two boards sending as the same room number. Keep showing the first; remember the other.
                if (u.otherSeen < 0 || nowMs - u.otherSeen > kOfflineMs) appendLog(unitName(s.from) + ": DUPLICATE number (two units use it)");
                u.otherUid = s.unitUid;
                u.otherSeen = nowMs;
                continue;
            }
            if ((s.flags & ic::kStatusTalkHeld) && !u.heldLogged) appendLog(unitName(s.from) + ": TALK held over 2 minutes (stuck button?) - Mute TALK stops it");
            u.heldLogged = s.flags & ic::kStatusTalkHeld;
            if ((s.flags & ic::kStatusCalling) && !u.callingLogged) {
                appendLog(unitName(s.from) + " is CALLING THE OFFICE - select it and hold \"Call selected room\" to answer");
                QApplication::beep();
                roomCallOpen_[s.from.key()] = addCall(unitName(s.from), "office", true);
            }
            if (!(s.flags & ic::kStatusCalling) && u.callingLogged && roomCallOpen_.contains(s.from.key())) {
                int i = roomCallOpen_.take(s.from.key());  // the room stopped calling before the office called back
                finishCall(i, QString("MISSED (stopped calling after %1 s)").arg((clock_.elapsed() - calls_[i].startMs) / 1000));
            }
            u.callingLogged = s.flags & ic::kStatusCalling;
            if ((s.flags & ic::kStatusMuted) != (u.status.flags & ic::kStatusMuted) && u.lastSeen >= 0)
                appendLog(unitName(s.from) + ((s.flags & ic::kStatusMuted) ? ": TALK muted" : ": TALK unmuted"));
            bool wasOffline = u.lastSeen >= 0 && clock_.elapsed() - u.lastSeen > kOfflineMs;
            if (u.lastSeen < 0 || wasOffline) appendLog(unitName(s.from) + (u.lastSeen < 0 ? " online" : " back online"));
            u.status = s;
            u.lastSeen = clock_.elapsed();
        } else if (type == ic::PacketType::Audio) {
            ic::AudioHeader h;
            const uint8_t* payload;
            size_t plen;
            if (!ic::decodeAudioData(buf, size_t(len), &h, &payload, &plen) || !ic::codecAvailable(h.codec)) continue;
            if (h.from.room == 0) continue;  // our own (or another console's) audio
            if (h.target != 0) continue;      // a call between two rooms, not for the office
            auto& t = talkers_[h.from.key()];
            if (!t) t = std::make_shared<Talker>();
            t->jb.push(h.seq, h.codec, payload, plen, h.level);
            if ((h.flags & ic::kAudioReply) && !t->answerLogged) {
                appendLog(unitName(h.from) + " answers the office");
                if (officeCall_ >= 0 && !calls_[officeCall_].done && officeCallReaches(calls_[officeCall_], h.from))
                    finishCall(officeCall_, "answered by " + unitName(h.from));
            }
            t->answerLogged = h.flags & ic::kAudioReply;
            t->lastPacket = clock_.elapsed();
        } else if (type == ic::PacketType::Reply) {
            ic::TextPacket r;
            if (!ic::decodeText(buf, size_t(len), &r) || r.targetRoom != 0) continue;
            QString text = QString::fromStdString(r.text);
            QStringList lines = text.split('\n', Qt::SkipEmptyParts);
            for (const QString& l : lines) appendLog(unitName(r.from) + ": " + l);
        }
    }
}

void ConsoleWindow::refreshTable() {
    qint64 now = clock_.elapsed();
    QString keep = selectedUnit();
    QList<UnitRow> rows = units_.values();
    std::sort(rows.begin(), rows.end(), [](const UnitRow& a, const UnitRow& b) { return a.status.from.key() < b.status.from.key(); });
    table_->setRowCount(int(rows.size()));
    int online = 0, offline = 0, battery = 0, talking = 0, problems = 0;
    for (int r = 0; r < rows.size(); r++) {
        const UnitRow& u = rows[r];
        bool on = u.lastSeen >= 0 && now - u.lastSeen <= kOfflineMs;
        const ic::StatusPacket& s = u.status;
        QString state, link, power, up, seen;
        QColor bg;
        if (!on) {
            state = u.lastSeen < 0 ? "never heard" : "OFFLINE";
            bg = QColor(255, 205, 205);
            offline++;
        } else {
            online++;
            bool talk = s.flags & ic::kStatusTalking;
            state = talk ? "talking" : "ok";
            if (talk) {
                talking++;
                bg = QColor(255, 236, 179);
            }
            static const char* faults[] = {"",          "E1 no Ethernet (on Wi-Fi)", "E2 no network", "Lo battery low", "dUP duplicate number",
                                           "oL output shorted (lamp / MISC / servo cable)"};
            bool dup = s.fault == ic::Fault::Duplicate || (u.otherSeen >= 0 && now - u.otherSeen <= kOfflineMs);
            QStringList notes;
            if (s.flags & ic::kStatusTalkHeld) notes << "TALK HELD >2 min";
            if (s.flags & ic::kStatusMuted) notes << "muted";
            if (dup) notes << faults[4];
            else if (s.fault != ic::Fault::None) notes << faults[int(s.fault)];
            if (s.flags & ic::kStatusCalling) notes.prepend("CALLING THE OFFICE");
            if (!notes.isEmpty()) state = (talk ? QString("talking, ") : QString()) + notes.join(", ");
            if (s.flags & ic::kStatusCalling) {
                bg = QColor(170, 205, 255);  // blue: a room wants the office
                problems++;
            } else if (dup || (s.flags & ic::kStatusTalkHeld) || s.fault == ic::Fault::LowBattery || s.fault == ic::Fault::Overload) {
                bg = QColor(255, 160, 160);  // red: needs someone now
                problems++;
            } else if (s.fault != ic::Fault::None || (s.flags & ic::kStatusMuted)) {
                if (!talk) bg = QColor(255, 214, 170);  // orange: degraded
                problems++;
            }
            link = s.link == ic::LinkType::Ethernet ? "Ethernet" : s.link == ic::LinkType::WiFi ? "Wi-Fi" : "none";
            power = s.power == ic::PowerSource::Battery ? QString("battery %1%").arg(s.battery) : QString("PoE");
            if (s.power == ic::PowerSource::Battery) {
                battery++;
                if (!bg.isValid()) bg = QColor(255, 244, 214);
            }
            up = duration(s.uptimeS);
        }
        seen = u.lastSeen < 0 ? "-" : duration((now - u.lastSeen) / 1000) + " ago";
        QString ppl;  // the unit's mmWave people sensor, if it has one
        if (on && s.radarKind) {
            const int n = s.radarPeople, q = s.radarQuietMin;
            ppl = n ? (s.radarKind == ic::kRadarTracking ? (n >= 3 ? QString("3 or more") : QString::number(n)) : QString("someone"))
                    : q == 255 ? QString("nobody yet") : q >= 254 ? QString("empty > 4 h") : q ? QString("empty %1 min").arg(q) : QString("empty");
        }
        QStringList cells = {unitName(s.from), unitIp(s.from), state, ppl, link, power, up, seen};
        for (int c = 0; c < cells.size(); c++) {
            QTableWidgetItem* it = table_->item(r, c);
            if (!it) table_->setItem(r, c, it = new QTableWidgetItem);
            it->setText(cells[c]);
            it->setBackground(bg.isValid() ? QBrush(bg) : QBrush());
            it->setForeground(bg.isValid() ? QBrush(Qt::black) : QBrush());
        }
        if (cells[0] == keep) table_->selectRow(r);
    }
    summary_->setText(QString("%1 online   %2 offline   %3 on battery   %4 talking   %5 need attention   %6 missed calls")
                          .arg(online).arg(offline).arg(battery).arg(talking).arg(problems).arg(missed_));
}

void ConsoleWindow::sendCommand() {
    QString c = cmd_->text().trimmed();
    if (c.isEmpty()) return;
    QString target;
    if (target_->currentIndex() == 2) {
        target = "all";
    } else {
        QString u = selectedUnit();
        if (u.isEmpty()) return appendLog("select a unit in the table first (or choose \"all units\")");
        target = target_->currentIndex() == 1 ? u.left(u.size() - (u.back().isLetter() ? 1 : 0)) : u;
    }
    sendText(target, c);
    cmd_->clear();
}

void ConsoleWindow::sendText(const QString& target, const QString& cmd) {
    ic::TextPacket t;
    t.type = ic::PacketType::Command;
    t.from = {0, 0};
    if (!ic::parseTarget(target.toStdString(), &t.targetRoom, &t.targetSub)) return appendLog("bad target " + target);
    t.text = cmd.toStdString();
    std::string key = key_->text().toStdString();
    if (key.empty()) return appendLog("enter the network key first");
    lastNonce_ = std::max(lastNonce_ + 1, QDateTime::currentMSecsSinceEpoch());
    t.text = ic::netauth::sign(key, uint64_t(lastNonce_), t);
    uint8_t buf[ic::kMaxPacketBytes + 16];
    size_t n = ic::encodeText(t, buf);
    sock_->writeDatagram(reinterpret_cast<const char*>(buf), qint64(n), kGroup, ic::kAudioPort);
    appendLog("> " + target + " " + (cmd.startsWith("webpass") || cmd.startsWith("netkey") ? cmd.section(' ', 0, 0) + " ****" : cmd));
}
