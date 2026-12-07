// The whole-school status page (web console, R1.7 step 1): every unit this unit hears, as a grid of
// rooms, refreshed every 2 s from /api/school. Served by any unit; the office normally keeps the
// office unit's /school open in Chrome, Edge or Firefox. Plain HTML + JS, no external files.
#include "WebUi.h"

namespace ic {

const char* schoolPage() {
    return R"PAGE(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>School intercom</title>
<style>
#alarm{position:fixed;inset:0;z-index:60;display:none;align-items:center;justify-content:center;background:rgba(10,12,16,.72)}
#alarm .al{width:min(760px,94vw);border-radius:14px;padding:26px 30px;color:#fff;box-shadow:0 10px 40px rgba(0,0,0,.5)}
#alarm .red{background:#b71c1c}#alarm .amber{background:#9a3412}
#alarm h1{font-size:44px;margin:0 0 6px;letter-spacing:1px}#alarm .big{font-size:26px;font-weight:700;margin:0 0 12px}
#alarm p,#alarm li{font-size:18px;line-height:1.35}#alarm li{margin-bottom:5px}#alarm .al{max-height:94vh;overflow:auto}#alarm ol{margin:8px 0 16px 22px;padding:0}
#alarm .alrow{display:flex;gap:12px;flex-wrap:wrap;align-items:center;margin-top:12px}
#alarm button{font-size:20px;font-weight:700;padding:14px 20px;border-radius:10px;border:2px solid #fff;background:#fff;color:#1d2330;cursor:pointer}
#alarm button.hot{background:#ffd54a}#alarm .fa button{font-size:16px;padding:9px 14px;background:transparent;color:#fff;font-weight:600}
#alarm input{font-size:16px;padding:9px;border-radius:8px;border:0;width:170px}#alarm #alnote{font-size:16px}
#albar{position:fixed;left:0;right:0;top:0;z-index:59;display:none;background:#b71c1c;color:#fff;font-weight:700;font-size:18px;padding:9px 16px;cursor:pointer;text-align:center}
:root{--bg:#f4f5f7;--card:#fff;--ink:#1d2330;--mute:#667085;--line:#dde1e7;--ok:#16803c;--okbg:#e7f6ec;--warn:#b45309;--warnbg:#fff4dc;
--bad:#c62828;--badbg:#fde8e8;--call:#1d4ed8;--callbg:#e0eaff;--talk:#7a5b00;--talkbg:#fff7cc}
@media (prefers-color-scheme:dark){:root{--bg:#13161c;--card:#1c2029;--ink:#e6e9ef;--mute:#98a2b3;--line:#2c3240;--ok:#4ade80;--okbg:#14301f;
--warn:#fbbf24;--warnbg:#33290f;--bad:#f87171;--badbg:#3a1717;--call:#8fb0ff;--callbg:#18234a;--talk:#fde68a;--talkbg:#332c0c}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{padding:10px 14px;border:1px solid var(--line);border-radius:10px;background:var(--card);display:flex;flex-wrap:wrap;gap:8px 18px;align-items:baseline;margin:0 0 14px}
h1{margin:0;font-size:22px}.mute{color:var(--mute);font-size:13px}a{color:inherit}
#sum{display:flex;flex-wrap:wrap;gap:8px}.n{padding:2px 10px;border-radius:99px;border:1px solid var(--line);font-size:13px}
main{padding:14px;max-width:1300px;margin:0 auto}
.floor{margin:0 0 6px;font-size:14px;color:var(--mute);font-weight:600}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px;margin-bottom:18px}
.room{background:var(--card);border:1px solid var(--line);border-left:6px solid var(--ok);border-radius:8px;padding:8px 10px;min-height:74px}
.room{cursor:pointer}.qans{display:block;margin-top:6px;width:100%;padding:8px 6px;font-weight:700;border:2px solid var(--call);border-radius:8px;background:#fff;color:var(--call);cursor:pointer;touch-action:none}.qans.hot{background:var(--call);color:#fff}.room.plan{border-left-color:var(--mute);opacity:.75}.room.sel{outline:3px solid var(--call);outline-offset:1px}
.tabs{display:flex;flex-wrap:wrap;gap:6px;margin:10px 0 12px;border-bottom:2px solid var(--line)}
.tabs button{font:600 14.5px system-ui,sans-serif;padding:9px 15px;border-radius:9px 9px 0 0;border:1px solid var(--line);border-bottom:0;background:var(--bg);color:var(--mute);cursor:pointer}
.tabs button.on{background:var(--card);color:var(--ink);box-shadow:inset 0 3px 0 var(--call)}
.tabs .cnt{display:inline-block;min-width:20px;margin-left:5px;padding:0 6px;border-radius:99px;background:var(--bad);color:#fff;font-size:12px;text-align:center}
[data-s]{display:none}[data-s].on{display:block}header[data-s].on{display:flex}body:not(.hasplan) #rooms{display:block}
.tabpage{display:contents}.panels{display:grid;grid-template-columns:repeat(auto-fit,minmax(380px,1fr));gap:14px;align-items:start}
.panel details{margin:8px 0;border-top:1px solid var(--line);padding-top:6px}.panel summary{cursor:pointer;font-weight:600}
.panel table{border-collapse:collapse;width:100%}.panel td{padding:4px 8px 4px 0;border-bottom:1px solid var(--line)}
.prob{border-left:6px solid var(--warn);background:var(--warnbg);border-radius:8px;padding:8px 10px;margin:0 0 8px}.prob.bad{border-left-color:var(--bad);background:var(--badbg)}
.prob.info{border-left-color:var(--line);background:var(--bg)}.prob b{font-size:16px}.prob .what{font-weight:700;margin-left:8px}.prob .do{margin:3px 0 0}
.prob button,dialog button{font:inherit;padding:5px 11px;border-radius:6px;border:1px solid var(--line);background:var(--card);color:var(--ink);cursor:pointer;margin:6px 6px 0 0}
.n.att{cursor:pointer;border-color:var(--bad);color:var(--bad);font-weight:700}.n.fine{cursor:pointer}
dialog{background:var(--card);color:var(--ink);border:1px solid var(--line);border-radius:12px;width:min(720px,94vw);max-height:86vh;overflow:auto;padding:14px 16px}
dialog::backdrop{background:rgba(0,0,0,.45)}dialog h2{margin:0 0 10px;font-size:18px}
#toast{position:fixed;left:50%;bottom:46px;transform:translateX(-50%);z-index:40;max-width:90vw;background:var(--ink);color:var(--bg);padding:9px 16px;border-radius:9px;font-weight:600;display:none}
.chip{display:inline-block;border:1px solid var(--line);border-radius:99px;padding:2px 4px 2px 10px;margin:2px 4px 2px 0}.chip button{padding:0 7px;border-radius:99px;margin-left:4px}
.panels{margin-top:6px}#rooms{margin-top:14px}.swbar,#smenu{display:none}body.hasplan:not(.win) #setwin{display:none}
/* Setup is a window over the page, 80% of it, so the page behind stays in sight. Top left: Close window, Back, the screen's number (S.3.1) and the idle countdown. */
body.setup.win #setwin>*{flex-shrink:0}body.setup.win #rooms{order:9}body.setup.win #setwin{display:flex;flex-direction:column;position:fixed;z-index:30;top:10%;left:10%;width:80%;height:80%;overflow:auto;background:var(--bg);border:2px solid var(--call);border-radius:12px;padding:0 14px 14px;box-shadow:0 0 0 100vmax rgba(0,0,0,.38)}
body.setup.win .swbar{display:flex;gap:10px;align-items:center;position:sticky;top:0;z-index:2;background:var(--bg);padding:10px 0;border-bottom:1px solid var(--line);margin-bottom:12px}
.swbar b{font-size:18px}.swbar button{font:600 14px system-ui,sans-serif;padding:7px 14px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--ink);cursor:pointer}
#swidle{margin-left:auto;font-weight:600;font-size:13px;color:var(--mute)}
body.setup.win #smenu{display:grid;grid-template-columns:repeat(auto-fit,minmax(250px,1fr));gap:10px;margin-bottom:12px}#smenu:empty{display:none!important}
#smenu button{text-align:left;font:600 16px system-ui,sans-serif;padding:13px 14px;border-radius:10px;border:1px solid var(--line);background:var(--card);color:var(--ink);cursor:pointer}
#smenu button b{color:var(--call);margin-right:8px}#smenu button span{display:block;font-weight:400;font-size:13px;color:var(--mute);margin-top:2px}
#idle{position:fixed;left:50%;bottom:6px;transform:translateX(-50%);z-index:28;background:var(--ink);color:var(--bg);padding:5px 16px;border-radius:99px;font-weight:600;font-size:14px;display:none}
.oprow{display:grid;grid-template-columns:1fr 1fr;gap:8px}.oprow .talkbar{margin:0;padding:10px 12px;align-content:start}.oprow #talk,#recbtn{width:100%}
#recbtn{font:600 17px system-ui,sans-serif;padding:14px 20px;border-radius:10px;border:2px solid var(--call);background:var(--card);color:var(--call);cursor:pointer}#recbtn.on{background:var(--bad);border-color:var(--bad);color:#fff}
#recbox{display:flex;flex-wrap:wrap;gap:6px}#recbox button{font:600 14px system-ui,sans-serif;padding:7px 12px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--ink);cursor:pointer}#recbox button.armed{background:var(--bad);border-color:var(--bad);color:#fff}
.empanel .prow{margin:0 0 4px}.empanel button{font:700 16px system-ui,sans-serif!important;padding:12px 18px!important;border-radius:10px!important;flex:1}
.empanel .em{border:2px solid var(--bad)!important;color:var(--bad)!important;background:var(--card)!important}.empanel .em.armed{background:var(--bad)!important;color:#fff!important}
.tabs .norm{margin-left:auto;border-radius:9px;border:1px solid var(--bad);color:var(--bad);background:var(--card)}
.panel{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px}
.panel h2{margin:0 0 8px;font-size:15px}
#extras{display:flex;flex-direction:column;gap:10px;margin:0 0 16px}#extras .talkbar,#extras .panel{margin:0}
.setupbar{display:flex;flex-wrap:wrap;gap:8px 10px;align-items:center;background:var(--card);border:1px solid var(--line);border-radius:10px;padding:10px 12px}
.setupbar input{font:inherit;padding:6px 8px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--ink);width:150px}
.setupbar button{font:600 14px system-ui,sans-serif;padding:7px 14px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--ink);cursor:pointer}
body:not(.setup) .panels{display:none}body.hasplan:not(.setup) #rooms{display:none}body.setup #setuppw{display:none}
@media(min-width:900px){
body.hasplan main{max-width:none;padding:0}
body.hasplan #quad{display:grid;gap:1px;background:var(--ink);grid-template-columns:1fr 1fr;grid-template-rows:calc(50% - 0.5px) auto minmax(0,1fr);grid-template-areas:"f3 f1" "f2 ps" "f2 x";height:100vh;min-height:520px;margin:0}
body.hasplan #plan .pside{grid-area:ps;background:var(--card);padding:7px 12px}body.hasplan:not(.setup) #plan .pside{display:none}
body.hasplan #extras{grid-area:x;overflow:auto;min-height:0;margin:0;background:var(--bg);padding:8px;display:flex;flex-direction:column;gap:8px}
body.hasplan #queue:empty{display:none}body.hasplan .setupbar{margin-top:auto}
body.hasplan #plan,body.hasplan #plan .floors{display:contents}
body.hasplan #plan .fl{display:flex;flex-direction:column;min-height:0;min-width:0;background:var(--bg);position:relative}
body.hasplan #plan .fl:nth-child(1){grid-area:f1}body.hasplan #plan .fl:nth-child(2){grid-area:f2}body.hasplan #plan .fl:nth-child(3){grid-area:f3}
body.hasplan #plan .fl figcaption{position:absolute;left:8px;bottom:8px;z-index:2;margin:0;font-size:15px;background:var(--card);border:1px solid var(--line);border-radius:6px;padding:1px 8px;pointer-events:none}body.hasplan #plan .fl .pv{flex:1;min-height:0;aspect-ratio:auto!important;max-height:none}
}.prow{display:flex;flex-wrap:wrap;gap:6px 8px;align-items:center;margin:6px 0}
.panel input,.panel select{font:inherit;padding:5px 7px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--ink)}
.panel button{font:inherit;padding:5px 11px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--ink);cursor:pointer}
.panel pre{white-space:pre-wrap;background:var(--bg);border:1px solid var(--line);border-radius:6px;padding:8px;margin:6px 0 0;font-size:12.5px;max-height:220px;overflow:auto}
#tkind{font:inherit;padding:6px 8px;border-radius:6px;border:1px solid var(--line);background:var(--card);color:var(--ink)}
.room b{font-size:22px;letter-spacing:.5px}.room .st{font-size:13px;font-weight:600}.room .d{font-size:12px;color:var(--mute)}
.ok{border-left-color:var(--ok)}.ok .st{color:var(--ok)}
.warn{border-left-color:var(--warn);background:var(--warnbg)}.warn .st{color:var(--warn)}
.bad{border-left-color:var(--bad);background:var(--badbg)}.bad .st{color:var(--bad)}
.call{border-left-color:var(--call);background:var(--callbg)}.call .st{color:var(--call)}
.talk{border-left-color:var(--talk);background:var(--talkbg)}.talk .st{color:var(--talk)}
#err{color:var(--bad);font-weight:600}
.talkbar{display:flex;flex-wrap:wrap;align-items:center;gap:10px 14px;background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px;margin:0 0 16px}
#talk{font:600 17px system-ui,sans-serif;padding:14px 26px;border-radius:10px;border:2px solid var(--bad);background:var(--card);color:var(--bad);cursor:pointer;user-select:none;touch-action:none}
#talk.on{background:var(--bad);color:#fff}
#tstate{font-weight:600}.meterbox{width:140px;height:8px;background:var(--line);border-radius:4px;overflow:hidden}#tmeter{height:100%;width:0;background:var(--ok)}
</style></head><body>
<div id="alarm"></div><div id="albar"></div>
<main><div id="err"></div>
<div id="quad">
<div id="plan"></div>
<div id="extras"><div class="oprow"><div class="talkbar"><button id="talk" title="Hold the button (or the space bar) and speak">Hold to speak to all rooms</button>
<select id="tkind" title="Who hears you"><option value="all">All rooms</option>
<option value="room">The selected room</option><option value="floor">The selected room's floor</option></select>
<div class="meterbox"><div id="tmeter"></div></div><span id="tstate" class="mute">Uses this PC's microphone. Rooms answer on the office unit.</span></div>
<div class="talkbar recbar"><button id="recbtn">Record message</button><span id="recbox"></span>
<span id="recnote" class="mute">Record a message, listen to it, then play it to all rooms.</span></div></div>
<div id="queue"></div>
<section class="panel empanel">
 <div class="prow"><button id="elock" class="em" data-k="lockdown" data-l="Lockdown">Lockdown</button><button id="eshel" class="em" data-k="shelter" data-l="Shelter in place">Shelter in place</button>
 <button id="eevac" class="em" data-k="evacuate" data-l="Evacuate">Evacuate</button><button id="eclear">All clear</button></div>
 <div class="mute"><span id="estate">…</span> <span id="emnote">To start one, press its button, then press it again. All clear needs the password.</span></div></section>
<div class="setupbar"><input type="password" id="setuppw" placeholder="Setup password" autocomplete="off"><button id="setupbtn">Open setup</button>
 <button id="setupwin" style="display:none">Back to the Setup window</button><span id="att"></span><span class="mute" id="setupnote"></span></div>
</div><span id="probn" hidden></span></div>
<div id="idle"></div>
<div id="setwin"><div class="swbar"><button id="swclose">Close window</button><button id="swup">Back</button><b id="swtitle">S Setup</b><span id="swidle"></span></div>
<div id="smenu"></div>
<header data-s="S.0"><h1>School intercom</h1><span id="sum"></span><span class="mute" id="via"></span></header>
<div id="rooms" data-s="S.0"></div>
<div class="panels">
<div class="tabpage">
<section class="panel" data-s="S.0"><h2>What needs attention now</h2><div id="probs"></div>
 <div class="mute">Each line says what is wrong and what to do about it. The same list opens from "need attention" at the top of the page, without the password.</div></section>
<section class="panel" data-s="S.0"><h2>History: faults and calls</h2>
 <div class="prow"><select id="lkind"><option value="">Faults and calls</option><option value="0">Faults</option><option value="1">Calls</option>
 <option value="all">Everything</option></select><span class="mute">Seen by this unit since it started. Newest first.</span></div>
 <div id="log" style="max-height:320px;overflow:auto"></div></section>
</div>
<div class="tabpage">
<section class="panel" data-s="S.3.2"><h2>The selected room</h2>
 <div id="selnote"><b>No room selected.</b> Click a room on the plan or in the list.</div>
 <div class="prow"><button id="dnd45">Do not disturb for 45 min</button><button id="dndoff">End do not disturb</button></div>
 <div class="prow"><button id="helpclr">Clear its call for help</button><button id="selmute">Switch its TALK off for 30 min</button><button id="selunmute">TALK back on</button></div>
 <div class="mute">Do not disturb: pages to everyone skip the room (a test, a nap); emergencies still sound. It must be ticked under Options.
 Switch TALK off when a button is stuck or misused: the room still hears everything.</div></section>
<section class="panel" data-s="S.3.1"><h2>Devices</h2>
 <div class="prow">Device <select id="dsel"></select><button id="ddel">Remove this device</button></div><div class="mute" id="dinfo"></div>
 <div class="prow">Add a device before it is installed: number <input type="number" id="dnew" min="1" max="999" style="width:5em"><button id="dadd">Add device</button><span class="mute" id="dadnote"></span></div>
 <div class="mute">Add the device here, put it on the plan and turn it the way it will face. Then install it and set that number on it: it shows as online by itself.
 Remove takes a device that is unplugged or was never installed off the list and the plan.</div>
 <div class="prow"><button id="dplace">Put it on the plan, turn it, place its text</button><button id="dcrop">Crop its view on the plan…</button><button id="aedit">Edit room and device areas…</button></div>
 <div class="mute">Crop its view: draw an outline for the device. The blue wedge that shows where the device looks is cut off at that outline.</div>
 <div class="mute">A room's area is what lights up on the plan for that room and where a click picks it. The editor opens a large view of one floor:
 fill a room with a click, or draw an outline and drag its corners.</div>
 <details><summary>Adding a new device</summary><div class="mute">Set its number on the device itself (hold SETUP for 3 seconds, UP and DOWN change the digit, MODE goes on and
 saves). It then appears in the list above marked NEW. Put it on the plan; if it watches a hall or another place without a room number, draw its area:
 the area lights up when that device calls, and a click inside it picks the device.</div></details>
 <details><summary>This device's settings (advanced)</summary>
 <div class="prow"><button id="dread">Read its settings</button><button id="dapply">Send the changed lines</button><span class="mute" id="dnote"></span></div>
 <textarea id="dtext" rows="7" spellcheck="false" style="width:100%;box-sizing:border-box;font:13px ui-monospace,Consolas,monospace"
  placeholder="The device's settings appear here, one per line: unit= is its number, group= the room it shares with other devices."></textarea></details></section>
<section class="panel" data-s="S.3.1"><h2>Office units, in order</h2>
 <div class="prow">First <input type="number" id="ofc" min="1" max="999" style="width:5em"> then <input type="number" id="ofc2" min="1" max="999" style="width:5em">
 then <input type="number" id="ofc3" min="1" max="999" style="width:5em"> then <input type="number" id="ofc4" min="1" max="999" style="width:5em"></div>
 <div class="prow"><button id="ofcfill">Show the present list</button><button id="ofcset">Save on all units</button></div><div id="ofcnow"></div>
 <div class="mute">Rooms call the first unit in this list when OFFICE is pressed. If it goes offline, the next one that is online takes over within a few seconds,
 and hands back when the first returns (tick Stand-in office unit under Options). Every unit in the list rings for calls.
 The acting office unit also keeps every device's school-wide settings up to date: a new or replaced device gets the office list, bells, zones, quiet hours
 and options by itself within about a minute.</div></section>
<section class="panel" data-s="S.3.2"><h2>Zones: sets of rooms to page together</h2>
 <div id="zlist"></div>
 <div class="prow"><b>Add or change:</b> number <input type="number" id="zn" min="1" max="8" value="1" style="width:4em"> name <input id="zname" placeholder="east" size="8">
 rooms <input id="zrooms" placeholder="101-112,201" size="16"><button id="zset">Save on all units</button><button id="zdel" style="display:none">Remove</button></div>
 <div class="mute">A saved zone appears in the "Who hears you" list beside the talk button.</div></section>
</div>
<div class="tabpage">
<section class="panel" data-s="S.2"><h2>Bells and timed sounds</h2>
 <div id="schedt"></div><pre id="sched" style="display:none"></pre>
 <div class="prow"><b>Add:</b> <input type="time" id="stime" value="11:30"><select id="sdays"><option value="mon-fri">Monday to Friday</option><option value="daily">every day</option><option value="weekend">weekend</option></select>
 <select id="ssound"><option>bell</option><option>lunch</option><option>chime</option><option>tone</option></select>
 for <select id="swho"><option value="all">everyone</option><option value="room">the selected room</option><option value="floor">its floor</option></select>
 <button id="sadd">Add</button></div>
 <div class="mute">Kept on every unit, so the bells ring even when this PC is off.</div></section>
<section class="panel" data-s="S.2"><h2>Days without bells</h2>
 <div class="prow"><button id="sskip">No bells today</button><button id="sresume">Bells back on today</button></div>
 <div id="offlist"></div>
 <div class="prow"><b>Add a day off:</b> <input type="date" id="soff"><button id="soffadd">Add</button></div></section>
<section class="panel" data-s="S.2"><h2>Quiet hours</h2>
 <div class="prow">From <input type="time" id="q1" value="18:00"> to <input type="time" id="q2" value="07:00"> turn every unit down by
 <input type="number" id="qdb" value="-12" min="-30" max="0" style="width:5em"> dB</div>
 <div class="prow"><button id="qset">Save on all units</button><button id="qoff">Switch quiet hours off</button></div>
 <div class="mute">Quiet hours must be ticked under Options.</div></section>
</div>
<div class="tabpage">
<section class="panel" data-s="S.1"><h2>What the operator is told</h2>
 <div class="mute">These steps appear on the office screen when an alarm or a call for help comes in. They start as a draft: change them to
 match the school's own emergency plan, and fill in the parts in [CAPITALS]. One step per line. {room} becomes the room number.</div>
 <div class="prow">Steps for <select id="stkind"><option value="lockdown">Lockdown</option><option value="evacuate">Evacuate</option><option value="shelter">Shelter</option>
 <option value="help">Help needed</option><option value="silent">Silent help call</option></select><button id="stsave">Save</button>
 <button id="stdef">Back to the draft</button><span id="stnote" class="mute"></span></div>
 <textarea id="sttext" rows="10" style="width:100%;box-sizing:border-box;font:inherit"></textarea>
 <div class="mute">Kept in this browser and in the backup file. Save a backup and restore it on every other office PC.</div></section>
</div>
<div class="tabpage">
<section class="panel" data-s="S.4"><h2>What the intercoms can do</h2>
 <div class="prow" id="feats"></div>
 <div class="mute">Each one is off until ticked. A tick is saved at once on this unit and sent to all units.</div></section>
<section class="panel" data-s="S.4"><h2>Reminder when this page is closed</h2>
 <div class="prow">The office unit chirps when no office page has been open for <input type="number" id="cwmin" min="1" max="60" value="1" style="width:4em"> min
 <button id="cwset">Save on all units</button><button id="cwoff">Off</button></div><div class="mute" id="cwnow"></div>
 <div class="mute">A short, quiet double chirp every 30 seconds from the office unit (or its stand-in) until this page is open again on a PC.
 It is silent during quiet hours and emergencies. Calls and alarms from the rooms still reach the office unit while the page is closed.</div></section>
<section class="panel" data-s="S.4"><h2>Volume limits</h2>
 <div class="prow">A room can set its speaker from <input type="number" id="vlo" min="-40" max="12" value="-18" style="width:5em"> dB
 to <input type="number" id="vhi" min="-40" max="12" value="6" style="width:5em"> dB <button id="vset">Save on all units</button><button id="voff">No limits</button></div>
 <div class="mute" id="vnow"></div>
 <div class="mute">0 dB is the normal volume; every 6 dB less is half as loud. The volume buttons on an intercom move in steps of 3 dB and stop at these
 limits, so a room can neither switch its intercom off nor make it too loud. Emergency signals are held to the same limits.</div></section>
<section class="panel" data-s="S.4"><h2>Nightly self-check</h2>
 <div class="prow">Check every speaker and microphone at <input type="time" id="sctime" value="02:30"><button id="scset">Save on all units</button>
 <button id="scoff">Off</button></div>
 <div class="mute">A unit that fails the check shows under Problems.</div></section>
</div>
<div class="tabpage">
<section class="panel" data-s="S.7"><h2>Radio messages to staff (LXMF)</h2>
 <div class="prow"><button id="lxon">Switch on</button><button id="lxoff">Switch off</button> <span id="lxnow"></span></div>
 <div class="prow">The office's address: <code id="lxaddr">-</code></div>
 <div class="prow">Shown to staff as <input id="lxname" maxlength="32" style="width:14em"><button id="lxnameset">Save</button></div>
 <div class="mute">Staff who carry a T-Deck (RatSpeak) or a phone with Sideband and a LoRa radio add the office's address as a contact. The intercom with the
 building's radio sends and receives for the office, also when the network is down. The address is made from the school's network key: a new key means a new
 address.</div></section>
<section class="panel" data-s="S.7"><h2>Contacts: who is told about alarms</h2>
 <div id="lxto"></div>
 <div class="prow">Address <input id="lxa" placeholder="32 digits and letters, as the radio shows it" style="width:22em"> name
 <input id="lxn" maxlength="16" style="width:9em"><button id="lxadd">Add</button></div>
 <div class="mute">Up to 8. Every contact gets a message when a lockdown, shelter in place or evacuation starts, at the all clear, and when a room calls for
 help. A contact must have been on the air near the building once before a message can reach it.</div></section>
<section class="panel" data-s="S.7"><h2>Write a message</h2>
 <div class="prow">To <select id="lxwho"></select> <input id="lxtext" maxlength="200" style="width:30em" placeholder="Up to 200 characters"><button id="lxsend">Send</button></div>
 <div class="prow"><button id="lxtest">Send a test to all contacts</button><button id="lxann">Announce the office's address now</button></div>
 <div class="mute" id="lxres"></div><div id="lxsent"></div>
 <div class="mute">The radio is slow: a message takes a few seconds, and it is tried three times. The line above says when it arrived, or that it did not.</div></section>
<section class="panel" data-s="S.7"><h2>Messages received</h2><div id="lxin"></div>
 <div class="mute">A message is text to read. Nothing a radio writes can start or clear an emergency or change a setting. NOT VERIFIED means the sender's
 radio had not been heard before, so its signature could not be checked. The list is kept until the office unit restarts.</div></section>
<section class="panel" data-s="S.5"><h2>Backup</h2>
 <div class="prow"><button id="bksave">Save a backup file</button><button id="bkload">Restore from a backup file…</button></div>
 <div class="mute" id="bknote">The file holds the plan, the dots, the areas and every device's settings. No passwords or keys.</div></section>
<section class="panel" data-s="S.5"><h2>Kept on the office units</h2>
 <div id="sitenote">…</div>
 <div class="mute">The plan, the dots, the room and device areas and the emergency steps are saved on the office unit this page is open on, a few seconds after a change.
 The other office units copy it by themselves, so the page shows the same from any office unit and on any office PC. The backup file is still the copy to keep somewhere safe.</div></section>
<section class="panel" data-s="S.5"><h2>A replaced or reset device</h2>
 <div class="mute">1. Restore from the backup file. 2. Set the room's number on the new device. 3. Choose it here and send.</div>
 <div class="prow">Device <select id="bkunit"></select><button id="bkunitgo">Send it its saved settings</button></div></section>
</div>
<div class="tabpage">
<section class="panel" data-s="S.6.2"><h2>Installer tests</h2>
 <div class="prow"><button id="tclosed">Coupling test: doors closed</button><button id="topen">Coupling test: doors open</button></div>
 <div class="prow"><button id="tcal">Auto-tune the selected room</button></div>
 <div class="mute">Coupling test: every unit plays a short sweep in turn (about 1 s each) while the others listen, to find
 rooms that hear each other. Run it once with the classroom doors closed and once with them open; rooms must be quiet.
 Auto-tune: the room's unit plays noise for 2 s to set its echo canceller. Results show under Commands.</div></section>
<section class="panel" data-s="S.6.2"><h2>Commands</h2>
 <div class="prow"><select id="ctarget"><option value="all">All units</option><option value="sel">The selected room</option></select>
 <input id="cmd" placeholder="stats" size="24"><button id="csend">Send</button></div>
 <div class="mute">The same commands as the USB console ("help" lists them), signed with this unit's network key.</div>
 <pre id="cout"></pre></section>
</div>
<section class="panel" data-s="S.3.1"><h2>Groups: devices that are called together</h2>
 <div id="glist"></div>
 <div class="prow"><b>Add or change:</b> room number <input type="number" id="gn" min="1" max="999" style="width:5em"> name <input id="gname" placeholder="gym" size="10">
 devices <input id="gunits" placeholder="296,297,298" size="16"><button id="gset">Save</button><span class="mute" id="gnote"></span></div>
 <div class="mute">The devices of a group share one room on the plan: give the group that room's number. The plan shows one button, "Call entire" and the
 group's name, in the middle of that room, and a call to the group reaches all of its devices. A device taken out of the list goes back to its own number.</div></section>
<section class="panel" data-s="S.3.2"><h2>Dots, text and direction</h2>
 <div class="prow"><button id="rmove">Move dots, place their text, turn them…</button><button id="aedit2">Edit room areas…</button></div>
 <div class="mute">The window closes and the plan tools show in the bottom-right corner. Click a dot: its text can go below, above, left or right of it,
 and Turn left and Turn right set the way the device faces. "Back to the Setup window" brings this window back.</div></section>
<section class="panel" data-s="S.3.3"><h2>The floor plan drawing (DXF)</h2>
 <div class="prow"><button id="xload">Load another DXF…</button><button id="xscale">Set the plan's scale…</button><button id="xdel">Remove the plan</button></div>
 <div class="mute">The drawing is read in this browser and kept on the office units with the dots and areas. The scale is needed to show people where they stand.</div></section>
<section class="panel" data-s="S.3.4"><h2>What happens in each emergency</h2>
 <table><tr><td><b>Lockdown</b></td><td>Every unit sounds the lockdown signal and its spoken message for a minute, then goes silent with its display and alarm light on.
 Camera shutters open. This screen shows the lockdown steps (S.1) in red until All clear.</td></tr>
 <tr><td><b>Shelter in place</b></td><td>Every unit sounds the shelter signal and its message for a minute, then stays lit. This screen shows the shelter steps.</td></tr>
 <tr><td><b>Evacuate</b></td><td>Every unit sounds the evacuate signal and its message for five minutes. This screen shows the evacuation steps.</td></tr>
 <tr><td><b>All clear</b></td><td>Only from this page, with the password. No intercom can clear an emergency.</td></tr></table>
 <div class="mute"><b>To start:</b> press Lockdown, Shelter in place or Evacuate on the main screen twice, or lift the clear lid on any intercom and press its red
 button: every unit goes to lockdown at once. Talking from this page still gets through during an emergency.</div>
 <h2 style="margin-top:12px">Parts of each sequence</h2><div id="seqt" class="mute">This office unit's firmware has no sequence switches yet.</div>
 <div class="mute">A tick is saved at once on this unit and sent to all units. The display and the red light on every intercom always show an emergency,
 and this screen always shows the steps; the parts above can be switched off for each kind.</div></section>
<section class="panel" data-s="S.6.1"><h2>The setup password</h2>
 <div class="mute">The password that opens Setup and clears an emergency is the office unit's web password. It can only be changed at the unit itself, over its USB
 cable, with the command <b>webpass</b> followed by the new password. This keeps anyone on the network from changing it. Set the same password on every office unit.</div></section>
<section class="panel" data-s="S.6.9"><h2>Flash firmware</h2>
 <div class="prow"><a href="/">Open this office unit's own page</a></div>
 <div class="mute">Its own page has the firmware update, its sound levels and its tests. Updating from the web must first be allowed on the unit over USB
 (command <b>netupdate on</b>). Problems (S.0) lists every device whose firmware differs from the office unit's.</div></section>
</div>
</div></div>
<dialog id="probdlg"><h2>What needs attention</h2><div id="probs2"></div><button id="probclose">Close</button></dialog><div id="toast"></div>
</div></main>
<script>
const gid=id=>document.getElementById(id);
let officeIps=[];
// ---- The plan, dots, areas and emergency steps live on the office units; this browser keeps a working copy ----
let siteMark="",siteLast=null,siteBusy=false,siteChanged=0,siteMsg="";
try{siteMark=localStorage.getItem("icSiteMark")||"";}catch(e){}
function siteBlob(){return JSON.stringify(Object.assign({kind:"intercom-site",v:1,steps:stepsAll(),groups:grpAll()},window.planApi.data()));}
function grpAll(){try{return JSON.parse(localStorage.getItem("icGroups1")||"{}")||{};}catch(e){return {};}}
function grpPut(g){try{localStorage.setItem("icGroups1",JSON.stringify(g||{}));}catch(e){}grpSig="";}
let grpSig="";
window.planGroupName=n=>{const g=grpAll()[n];return g&&g.name?String(g.name):"";};
function siteNote(s,t){const e=document.getElementById("sitenote");if(e)e.innerHTML=!s.ok?"This unit cannot keep the plan (no storage for it): it stays in this browser and in the backup file."
  :(s.rev?"<b>Saved on this unit:</b> version "+s.rev+", "+Math.round(s.size/1024)+" kB. ":"<b>Nothing saved on this unit yet.</b> ")+(t||siteMsg);}
async function siteSync(s){
  if(!s||!window.planApi||siteBusy)return;if(!s.ok){siteNote(s);return;}
  siteBusy=true;
  try{const cur=siteBlob(),mark=s.rev+":"+s.hash;if(siteLast===null)siteLast=cur;
    const dirty=cur!==siteLast,has=!!window.planApi.data().plan;
    if(dirty&&!siteChanged)siteChanged=Date.now();
    if(s.rev&&mark!==siteMark&&!dirty){  // the unit holds another version than this browser last saw: take it
      const r=await fetch(location.origin+"/api/site",{cache:"no-store"});
      if(r.ok){const d=JSON.parse(await r.text());
        if(d&&d.kind==="intercom-site"){if(d.groups)grpPut(d.groups);if(d.steps){try{localStorage.setItem("icSteps1",JSON.stringify(d.steps));}catch(e){}stVer++;stepsShow();}
          window.planApi.restore(d);siteLast=siteBlob();siteMark=mark;try{localStorage.setItem("icSiteMark",mark);}catch(e){}siteMsg="This browser shows that version.";}}
    }else if((dirty&&Date.now()-siteChanged>4000)||(!s.rev&&has&&siteMark!=="up")){  // changed here (or the unit has none yet): save it on the unit
      const bytes=new TextEncoder().encode(cur);let ans="";siteNote(s,"Saving…");
      for(let off=0;off<bytes.length;off+=4000){
        const r=await fetch(location.origin+"/api/site/put?off="+off+"&total="+bytes.length,{method:"POST",headers:{"X-Intercom":"1","Content-Type":"text/plain"},body:bytes.slice(off,off+4000)});
        ans=await r.text();if(!r.ok)throw new Error(ans);}
      const m=ans.match(/^saved (\d+) (\d+)/);if(!m)throw new Error(ans||"no answer");
      siteLast=cur;siteChanged=0;siteMark=m[1]+":"+m[2];try{localStorage.setItem("icSiteMark",siteMark);}catch(e){}siteMsg="This browser shows that version.";
    }else if(mark===siteMark&&!dirty)siteMsg="This browser shows that version.";
    else if(dirty)siteMsg="A change here is about to be saved.";
    siteNote(s);
  }catch(e){siteChanged=Date.now()+20000;siteNote(s,"Could not save on the unit: "+esc(String(e.message))+". Trying again shortly.");}
  siteBusy=false;}
const EMERG=["","LOCKDOWN","EVACUATE","SHELTER"];let selfFw="";
// People seen by a unit's mmWave sensor: u.ppl = [people in the room, minutes empty], u.radar[0] = 1 presence only, 2 counts people.
function pplText(n,q,k){return n?(k===2?(n>=3?"3 or more people":n+(n===1?" person":" people")):"someone here"):q===255?"nobody seen yet":q>=254?"empty over 4 h":q?"empty "+q+" min":"empty";}
let pplLine="";
function pplSum(us){const g={};
  for(const u of us){if(!u.online||!u.ppl||!u.radar)continue;const r=g[u.group]=g[u.group]||{n:0,k:0,q:255};  // several units in one room: the one that sees most
    r.n=Math.max(r.n,u.ppl[0]);r.k=Math.max(r.k,u.radar[0]);r.q=Math.min(r.q,u.ppl[1]);}
  const rs=Object.keys(g).sort((a,b)=>a-b);pplLine="";if(!rs.length)return"";
  const w=rs.filter(r=>g[r].n);let t=0,more=false;for(const r of w){t+=g[r].n;more=more||g[r].k===1||g[r].n>=3;}
  const head=(more?"at least ":"")+t+(t===1?" person":" people")+" in "+w.length+" of "+rs.length+" rooms with a sensor";
  pplLine="People sensors: "+head+(w.length?". "+w.map(r=>"Room "+r+": "+(g[r].k===2?(g[r].n>=3?"3 or more":g[r].n):"someone")).join(" · "):"")+". Rooms without a sensor are not counted.";
  return `<span class="n" title="${esc(rs.map(r=>r+": "+pplText(g[r].n,g[r].q,g[r].k)).join("\n"))}">${head}</span>`;}
const FAULT=["","E1 no Ethernet (on Wi-Fi)","E2 no network","Lo battery low","dUP duplicate number","oL output shorted"];
function card(u){
  let cls="ok",st="OK",d=[];
  d.push(u.link==="ethernet"?"Ethernet":u.link==="wifi"?"Wi-Fi":"no link");
  d.push(u.power==="battery"?"battery "+u.battery+"%":"PoE");
  if(u.group&&u.group!==u.room)d.push("group "+u.group);
  if(u.ppl&&u.radar)d.unshift("<b>"+pplText(u.ppl[0],u.ppl[1],u.radar[0])+"</b>");
  if(u.fw&&selfFw&&u.fw!==selfFw)d.push("firmware "+u.fw);
  if(u.flags2&1)d.push("do not disturb");
  const f=u.flags;
  if(u.planned){cls="plan";st="NOT INSTALLED YET";d=["added in Setup"];}
  else if(!u.online){cls="bad";st="OFFLINE";d=["last heard "+u.age_s.toFixed(0)+" s ago"];}
  else if(u.emergency){cls="bad";st="EMERGENCY: "+EMERG[u.emergency];}
  else if(u.flags2&2){cls="bad";st="SILENT HELP CALL";}
  else if((f&32)&&(f&128)){cls="bad";st="HELP NEEDED";}
  else if(f&32){cls="call";st="CALLING THE OFFICE";}
  else if(f&64){cls="bad";st="SELF-CHECK FAILED";}
  else if(u.fault===4||u.fault===5||u.fault===3||(f&16)){cls="bad";st=(f&16)?"TALK HELD >2 min":FAULT[u.fault];}
  else if(u.fault||(f&8)){cls="warn";st=u.fault?FAULT[u.fault]:"TALK muted";}
  else if(f&1){cls="talk";st="talking";}
  const sel=selRoom&&selRoom.room===u.room?" sel":"";
  return `<div class="room ${cls}${sel}" data-room="${u.room}" data-group="${u.group}"><b>${u.unit}</b><div class="st">${st}</div><div class="d">${d.join(" · ")}</div></div>`;
}
// Devices added or removed by hand in Setup (kept with the plan): a number added before its device is installed is shown as
// "not installed yet" until the device is heard online; a device taken off the list stays off while it is offline.
function fakeDev(n){return{unit:String(n),room:+n,ip:"",group:+n,link:"none",power:"poe",battery:0,flags:0,fault:0,online:false,age_s:0,fw:"",emergency:0,flags2:0,sync:-1,planned:true};}
function mergeDevs(us){const P=window.planApi;if(!P||!P.devs)return us;const d=P.devs(),out=[];
  for(const u of us){const k=String(u.unit);if(d.gone.includes(k)){if(!u.online)continue;P.devSeen(k);}else if(u.online&&d.planned.includes(k))P.devSeen(k);out.push(u);}
  for(const n of d.planned.slice())if(!out.some(u=>String(u.unit)===n))out.push(fakeDev(n));
  return out;}
async function tick(){
  try{
    const r=await fetch(location.origin+"/api/school",{cache:"no-store"});
    if(!r.ok)throw new Error(r.status+" "+r.statusText);
    const j=await r.json();
    document.getElementById("err").textContent="";
    document.getElementById("via").textContent="via unit "+j.self+" · "+new Date().toLocaleTimeString();
    j.units=mergeDevs(j.units);
    const us=j.units.sort((a,b)=>a.room-b.room);
    const c={on:0,off:0,call:0,bad:0,talk:0,plan:0};
    for(const u of us){if(u.planned){c.plan++;continue}if(!u.online){c.off++;continue}c.on++;if(u.flags&32)c.call++;if(u.flags&1)c.talk++;
      if(u.fault||(u.flags&(8|16)))c.bad++;}
    document.getElementById("sum").innerHTML=`<span class="n">${c.on} online</span><span class="n">${c.off} offline</span>`+
      `<span class="n">${c.call} calling</span><span class="n">${c.talk} talking</span>`+(c.plan?`<span class="n">${c.plan} not installed yet</span>`:"")+pplSum(us);
    {const pc=drawProbs(us);document.getElementById("sum").innerHTML+=pc;document.getElementById("att").innerHTML=pc.indexOf("n att")>0?pc.replace('id="probchip"','id="probchip2"'):"";}
    const floors={};for(const u of us){const fl=Math.floor(u.room/100);(floors[fl]=floors[fl]||[]).push(u);}
    document.getElementById("rooms").innerHTML=Object.keys(floors).sort((a,b)=>a-b).map(fl=>
      `<div class="floor">${fl==="0"?"Office / other":"Floor "+fl}</div><div class="grid">${floors[fl].map(card).join("")}</div>`).join("");
    siteSync(j.site);lastPinBad=j.pinbad||[];lastSchool=j;drawDevs(us);drawGroups(us);selfFw=j.fw||"";drawFeats(j.features||0);drawQueue(j.queue||[]);callWatch(us);drawAlarm(us,j.queue||[]);drawZones((j.features&4)?j.zones||[]:[]);
    {const e=document.getElementById("alppl");if(e)e.textContent=pplLine;}
    drawLx(j.lxmf);drawSeq(j.seq);gid("vnow").textContent=!j.vollimit?"This office unit's firmware has no volume limits yet.":j.vollimit[0]<=-40&&j.vollimit[1]>=12?"Now: no limits.":"Now: "+j.vollimit[0]+" dB to "+j.vollimit[1]+" dB.";
    document.getElementById("cwnow").textContent=j.conwatch?"Now: on, after "+j.conwatch+" min.":"Now: off.";
    {const o=j.offices||[],ns=us.filter(u=>u.online&&u.sync===0).length;
     document.getElementById("ofcnow").innerHTML=o.length?"<b>Now:</b> "+o.join(", then ")+". Acting as the office: <b>"+j.acting+"</b>"+(j.acting!==o[0]?" (unit "+o[0]+" is offline)":"")+
       ". "+(ns?ns+" device"+(ns>1?"s are":" is")+" being sent the school settings.":"Every device has the same school settings."):"No office unit set.";
     officeIps=o.filter(n=>String(n)!==String(j.self)).map(n=>us.find(u=>u.room===n&&u.online)).filter(u=>u).map(u=>({unit:u.unit,ip:u.ip}));}
    {const em=us.filter(u=>u.online&&u.emergency);
     document.getElementById("estate").textContent=em.length?EMERG[em[0].emergency]+" on "+em.length+" of "+c.on+" units online":"No emergency.";}
    if(window.planUpdate)planUpdate(us);  // floor plan map (/floorplan.js)
  }catch(e){document.getElementById("err").innerHTML="Can't reach the unit: "+esc(String(e.message))+(officeIps.length?" &nbsp; Its stand-in has the same page: "+
      officeIps.map(o=>'<a href="http://'+o.ip+'/school">open the office page on unit '+o.unit+"</a>").join(" or ")+" (the plan is kept per address: restore it there from the backup file).":"");}
}
tick();setInterval(tick,2000);

// ---- Features (R3.2): switches, office and stand-in, quiet hours, zones, the waiting queue ----------
const FEATS=[["reason","Help needed: OFFICE pressed again while it rings, or held 1.5 s (one press is a question)"],["queue","Call queue: rooms wait in order, help first"],
  ["zones","Zones: page a set of rooms"],["dnd","Do not disturb for a room"],["quiet","Quiet hours"],
  ["silent","Silent help call: TALK and OFFICE held together 1 s, the office hears the room"],["failover","Stand-in office unit"],
  ["lockdown","Red button: lockdown on every unit at once (only this page clears it)"]];
let featBits=-1,zoneSig="";
function drawFeats(bits){if(bits===featBits)return;featBits=bits;
  document.getElementById("feats").innerHTML=FEATS.map((f,i)=>`<label style="display:block"><input type="checkbox" data-f="${f[0]}" ${bits&(1<<i)?"checked":""}> ${f[1]}</label>`).join("");}
async function both(c){const r=await cmd(c);out("> "+c+"   ("+r+")");return sendTo("all",c);}
document.getElementById("feats").addEventListener("change",async e=>{const f=e.target.dataset.f;if(!f)return;
  if(f==="silent"&&e.target.checked&&!confirm("A silent help call opens the room's microphone to the office for 2 minutes with no sound in the room. Switch it on for all units?")){e.target.checked=false;return;}
  await both("feature "+f+(e.target.checked?" on":" off"));featBits=-1;});
// A room starts calling the office: its room is highlighted on the plan and this PC rings (two short warbles every
// 2 s, 10 s at most, if the browser allows sound). When the call ends the highlight goes away again.
let callSeen={},callHot=null,rctx=null,ringT=0;
function ringTone(){try{rctx=rctx||new AudioContext();if(rctx.state!=="running")rctx.resume();const t=rctx.currentTime;
  for(let b=0;b<2;b++)for(let k=0;k<7;k++){const o=rctx.createOscillator(),g=rctx.createGain();o.frequency.value=k%2?1320:1050;g.gain.value=0.12;
    o.connect(g);g.connect(rctx.destination);o.start(t+b*0.5+k*0.05);o.stop(t+b*0.5+k*0.05+0.05);}}catch(e){}}
function callWatch(us){const now=Date.now();let ring=false;
  for(const u of us){const on=u.online&&(u.flags&32);
    if(!on){if(callSeen[u.unit]){delete callSeen[u.unit];if(callHot===u.unit){callHot=null;if(window.planHot)window.planHot(0);}}continue;}
    if(!callSeen[u.unit]){callSeen[u.unit]=now;callHot=u.unit;if(window.planHot)window.planHot(u.group||u.room);}
    if(now-callSeen[u.unit]<10000)ring=true;}
  if(ring&&now-ringT>1900){ringT=now;ringTone();}}
// ---- Alarm panels: the operator is told what happened and what to do, with one big button for each thing ----
// A lockdown (the red button on an intercom, or this page) fills the screen in red until All clear. A call for help
// (HELP NEEDED or a silent help call) fills it in orange until someone closes that call. "Show the plan" folds the
// panel into a bar at the top, so the plan can be used; a new alarm opens it again.
let alSig="",alMin=false,alT=0,alRoom=0,stVer=0;
// What the operator is told, step by step. A draft: the school changes it in Setup ("What the operator is told").
const STEPS_DEF={
lockdown:["Call 911. Say: lockdown at [SCHOOL NAME AND ADDRESS], started from {room}.",
 "Hold 'Talk to everyone' and say twice: 'Lockdown. Locks, lights, out of sight.'",
 "Lock the office door, turn off the lights and stay out of sight of doors and windows.",
 "Tell [PRINCIPAL OR PERSON IN CHARGE, PHONE].",
 "Do not open a door for anyone. Wait for the police.",
 "Stay by this screen: rooms can still call. Do not press All clear until the police or the person in charge says so."],
evacuate:["Call 911 if there is fire, smoke or a smell of gas. Say what and where.",
 "Hold 'Talk to everyone' and say twice: 'Evacuate to [ASSEMBLY POINT].'",
 "Take the sign-in sheets, the attendance lists and the emergency folder.",
 "Go to [ASSEMBLY POINT]. Check that every class is counted. Tell the fire service at once if anyone is missing.",
 "Nobody goes back inside until the fire service or the person in charge says so. Then press All clear."],
shelter:["Hold 'Talk to everyone' and say twice what the danger is and what to do. For a tornado: 'Shelter. Move to the inner halls, away from windows.'",
 "Bring in anyone who is outside.",
 "Call 911 if anyone is hurt or the building is damaged.",
 "Press All clear when the danger has passed."],
help:["Hold 'Talk to room {room}' and ask: 'Room {room}, this is the office. What do you need?'",
 "Someone is hurt or ill: send [FIRST-AID PERSON] with the first-aid kit. Call 911 if they are not breathing, unconscious, bleeding badly or having a seizure.",
 "A fight, a threat or someone who should not be there: send [ADMINISTRATOR]. If anyone is in danger, press 'Lockdown now' and call 911.",
 "No answer within 30 seconds: send an adult to the room now and keep trying.",
 "Close the call when help is in the room."],
silent:["Do not talk to the room and do not ring it. Listen on the office unit: it plays the room for 2 minutes.",
 "If you hear threats, a weapon, screaming or a fight: press 'Lockdown now' and call 911.",
 "If you hear nothing clear: tell [PRINCIPAL OR PERSON IN CHARGE] and have an adult look into the room from the hall, not going in alone.",
 "Close the call only when someone has seen that the teacher is safe."]};
function stepsAll(){try{return JSON.parse(localStorage.getItem("icSteps1")||"{}")||{};}catch(e){return {};}}
function stepsOf(kind){const t=stepsAll()[kind];return typeof t==="string"&&t.trim()?t.split("\n").map(x=>x.trim()).filter(x=>x):STEPS_DEF[kind];}
function stepsHtml(kind,room){return "<ol>"+stepsOf(kind).map(x=>"<li>"+esc(x.split("{room}").join(room))+"</li>").join("")+"</ol>";}
function stepsShow(){gid("sttext").value=stepsOf(gid("stkind").value).join("\n");gid("stnote").textContent=stepsAll()[gid("stkind").value]?"The school's own text.":"The draft.";}
function stepsPut(v){const a=stepsAll(),k=gid("stkind").value;if(v)a[k]=v;else delete a[k];try{localStorage.setItem("icSteps1",JSON.stringify(a));}catch(e){}stVer++;stepsShow();}
setTimeout(()=>{gid("stkind").onchange=stepsShow;gid("stsave").onclick=()=>{stepsPut(gid("sttext").value.trim());gid("stnote").textContent="Saved.";};
gid("stdef").onclick=()=>{if(confirm("Put the draft back for this one?"))stepsPut("");};stepsShow();},0);
function alHold(b,pick){b.addEventListener("pointerdown",async e=>{e.preventDefault();b.setPointerCapture(e.pointerId);b.classList.add("hot");pick();updTarget();await startTalk();});
  const up=()=>{b.classList.remove("hot");stopTalk();};b.addEventListener("pointerup",up);b.addEventListener("pointercancel",up);}
async function allClear(pw,note){
  if(!pw){note("Type the web password.");return;}
  try{const r=await fetch(location.origin+"/api/status",{cache:"no-store",headers:{Authorization:"Basic "+btoa("admin:"+pw)}});
    if(!r.ok){note(r.status===429?"Too many wrong passwords: wait 30 seconds.":"Wrong password.");return;}
  }catch(e){note("Could not check the password.");return;}
  const r=await cmd("emergency clear all");out("> emergency clear   ("+r+")");tick();}
function drawAlarm(us,q){
  const box=gid("alarm"),bar=gid("albar"),em=us.filter(u=>u.online&&u.emergency),hq=q.filter(w=>w.urgent||w.silent);let h="",sig="",bt="";
  if(em.length){const by=us.filter(u=>u.online&&(u.flags2&4)).map(u=>u.room),k=EMERG[em[0].emergency];
    sig="E"+em[0].emergency+":"+by.join()+":"+stVer;bt=k+" is on. Click here to show the alarm.";
    if(sig!==alSig)alT=Date.now();
    h=`<div class="al red"><h1>${k}</h1><p class="big">${by.length?"Red button pressed in room "+by.join(", "):"Started from the office"}, ${new Date(alT).toLocaleTimeString()}</p>
<p>Every intercom is already showing and sounding the alarm. You do not have to start anything.</p>
<p id="alppl"></p>
${stepsHtml(["","lockdown","evacuate","shelter"][em[0].emergency],by.length?"room "+by.join(", "):"the office")}
<div class="alrow"><button id="altalk">Hold to talk to everyone</button><button id="almin">Show the plan</button></div>
<div class="alrow fa"><input type="password" id="alpw" placeholder="web password" autocomplete="off"><button id="alclr">False alarm: all clear</button><span id="alnote"></span></div></div>`;
  }else if(hq.length){const w=hq[0];alRoom=w.room;sig="H"+w.room+(w.silent?"s":"u")+hq.length+":"+stVer;bt=(w.silent?"SILENT HELP CALL":"HELP NEEDED")+" in room "+w.room+". Click here.";
    h=`<div class="al amber"><h1>${w.silent?"SILENT HELP CALL":"HELP NEEDED"}</h1><p class="big">Room ${w.room} <span id="alwait"></span></p>
<p>${w.silent?"Someone in this room asked for help without making a sound. Nothing you say is heard in that room.":"Someone in this room pressed for help."}</p>
${stepsHtml(w.silent?"silent":"help",w.room)}
<div class="alrow">${w.silent?"":'<button id="alroom">Hold to talk to room '+w.room+"</button>"}<button id="allock">Lockdown now</button></div>
<div class="alrow fa"><button id="aldone">Help is on the way: close this call</button><button id="almin">Show the plan</button><span>${hq.length>1?(hq.length-1)+" more waiting":""}</span></div></div>`;}
  if(sig!==alSig){alSig=sig;alMin=false;box.innerHTML=h;const on=(id,f)=>{const e=gid(id);if(e)e.onclick=f;};
    on("almin",()=>{alMin=true;drawAlarm(us,q);});
    on("alclr",()=>allClear(gid("alpw").value,t=>{gid("alnote").textContent=t;}));
    on("allock",async()=>{if(!confirm("Start a LOCKDOWN on every unit?"))return;const r=await cmd("emergency lockdown all");out("> emergency lockdown   ("+r+")");tick();});
    on("aldone",async()=>{await sendTo(String(alRoom),"callofc off");tick();});
    if(gid("alpw"))gid("alpw").addEventListener("keydown",e=>{e.stopPropagation();if(e.key==="Enter")gid("alclr").click();});
    if(gid("altalk"))alHold(gid("altalk"),()=>{gid("tkind").value="all";});
    if(gid("alroom"))alHold(gid("alroom"),()=>{selRoom={room:alRoom,group:0};planOne=true;planMany=false;gid("tkind").value="room";});}
  if(gid("alwait")&&hq.length)gid("alwait").textContent="waiting "+hq[0].wait_s+" s";
  box.style.display=h&&!alMin?"flex":"none";bar.style.display=h&&alMin?"block":"none";bar.textContent=bt;bar.onclick=()=>{alMin=false;box.style.display="flex";bar.style.display="none";};
  if(h&&!alMin&&Date.now()-ringT>1900){ringT=Date.now();ringTone();}}
// ---- Problems: what is wrong with which device, and what to do about it (also opens from the header, no password) ----
function probList(us){const P=[],P0=window.planApi;const add=(u,cls,what,todo,btn)=>P.push({u:u.unit,cls,what,todo,btn:btn||""});
  for(const u of us){const f=u.flags;
    if(u.planned){add(u,"info","Added in Setup, not installed yet","Install the device and set its number to "+esc(u.unit)+" (hold SETUP for 3 seconds, UP and DOWN change the digit, MODE saves). It shows as online by itself.");continue;}
    if(!u.online){const m=Math.round(u.age_s/60);add(u,"bad","OFFLINE"+(m?", not heard for "+m+" min":""),"Look at the device. Display dark: it has no power, so check the network cable at the device and its port on the PoE switch. Display lit: push both plugs in until they click, then try another switch port.");continue;}
    if(u.fault===4)add(u,"bad","Two devices have this number (dUP)","On one of the two, hold SETUP for 3 seconds and give it its own number (UP and DOWN change the digit, MODE saves).");
    if(u.fault===5)add(u,"bad","Speaker output shorted (oL)","Unplug the device and check the speaker wires for a pinch or a bare end. If the wires are good, replace the device.");
    if(u.fault===3)add(u,"bad","Battery low (Lo)","It is running on its battery. Check its power: the network cable and the switch port. It stops when the battery is empty.");
    if(u.fault===1)add(u,"warn","No Ethernet, working over Wi-Fi (E1)","It still works. Check the network cable and the switch port when convenient.");
    if(u.fault===2)add(u,"warn","No network (E2)","Check the network cable at the device and at the switch.");
    if(f&64)add(u,"bad","Failed the speaker and microphone self-check","Call the room and ask for an answer. If one direction is silent, check that nothing covers the speaker or microphone; if it stays silent, replace the device.");
    if(f&16)add(u,"bad","TALK held for over 2 minutes","Something is leaning on its TALK button, or the button is stuck. Ask the room to look. Until then you can switch its TALK off; the room still hears everything.",`<button data-u="${u.unit}" data-c="mute 30">Switch its TALK off for 30 min</button>`);
    else if(f&8)add(u,"warn","Its TALK is switched off from the office","It comes back by itself when the time is up.",`<button data-u="${u.unit}" data-c="mute off">Switch TALK back on now</button>`);
    if(u.sync===0)add(u,"info","Its school settings are being brought up to date","Nothing to do: the office unit is sending it the office list, bells, zones and options. If this line stays for more than a few minutes, check that the device has the school's network key (set over USB).");
    if(P0&&!P0.placed(u))add(u,"info","New: not on the plan yet","Open Setup, S.3.1 Devices, choose it and press Put it on the plan.");
    if(u.fw&&selfFw&&u.fw!==selfFw)add(u,"info","Different firmware ("+esc(u.fw)+"; the office unit has "+esc(selfFw)+")","It works, but update it with the update tool so that all devices match.");}
  for(const r of lastPinBad)P.push({u:r,cls:"bad",what:"Another board answers with this office unit's number",todo:"If you replaced office unit "+r+" yourself, open Setup and accept the new board here. If you did not, someone has set another intercom to the office unit's number: find it and give it its own number. Until it is accepted, that board is not used as an office unit and the next unit in the list acts as the office.",btn:`<button data-pin="${r}">I replaced it: accept the new board as office unit ${r}</button>`});
  const rank={bad:0,warn:1,info:2};return P.sort((a,b)=>rank[a.cls]-rank[b.cls]);}
let probSig="",lastPinBad=[];
function drawProbs(us){const P=probList(us),n=P.filter(p=>p.cls!=="info").length,sig=JSON.stringify(P);
  if(sig!==probSig){probSig=sig;const h=P.length?P.map(p=>`<div class="prob ${p.cls}"><b>${p.u}</b><span class="what">${p.what}</span><div class="do"><b>What to do:</b> ${p.todo}</div>${p.btn}</div>`).join("")
      :'<div class="prob info"><b>Nothing needs attention.</b> Every device is online and reports no fault.</div>';
    document.getElementById("probs").innerHTML=h;document.getElementById("probs2").innerHTML=h;document.getElementById("probn").innerHTML=n?'<span class="cnt">'+n+"</span>":"";}
  return `<span class="n ${n?"att":"fine"}" id="probchip" title="Click: what is wrong and what to do">${n?n+" need attention: what to do":"no problems"}</span>`;}
document.getElementById("sum").addEventListener("click",e=>{if(e.target.id==="probchip")document.getElementById("probdlg").showModal();});
document.getElementById("att").addEventListener("click",e=>{if(e.target.id==="probchip2")document.getElementById("probdlg").showModal();});
document.getElementById("probclose").onclick=()=>document.getElementById("probdlg").close();
for(const id of ["probs","probs2"])document.getElementById(id).addEventListener("click",e=>{const b=e.target.dataset;
  if(b.pin){if(!document.body.classList.contains("setup")){alert("Open Setup with the web password first, then press this again under Problems.");return;}
    if(confirm("Accept the board that now answers as "+b.pin+" as the office unit?"))both("officepin accept "+b.pin);return;}
  if(b.c&&confirm(e.target.textContent+": device "+b.u+"?"))sendTo(b.u,b.c);});
// ---- Setup tabs ----
// ---- Setup screens: a tree with a number each (S.3.1), shown in the Setup window. A screen with screens under it is a menu. ----
const SCR=[["S","Setup",""],["S.0","Logs and information","Every device's state, what needs attention, the history of faults and calls"],
 ["S.1","Emergency messages","What the operator is told to do in each emergency"],["S.2","Bells and quiet times","Timed bells, days without bells, quiet hours"],
 ["S.3","Rooms and devices","Devices, rooms, the floor plan, emergency sequences"],["S.3.1","Devices","Add, remove and set up devices; groups; the office units"],
 ["S.3.2","Rooms","The selected room, room areas, dots with their text and direction, zones"],["S.3.3","Floor plan (DXF)","Load or replace the drawing, set its scale"],
 ["S.3.4","Sequences","What happens in a lockdown, a shelter in place and an evacuation"],["S.4","Options","What the intercoms can do, reminders, the nightly self-check"],
 ["S.5","Backup and restore","Save everything to a file, restore it, set up a replaced device"],["S.6","Installer","Password, tests, commands, firmware"],
 ["S.6.1","Setup password","How the password is changed"],["S.6.2","Tests and commands","Coupling test, auto-tune, console commands"],["S.6.9","Flash firmware","Update a unit's firmware"],
 ["S.7","Radio messages","Text messages by LoRa to and from staff radios (T-Deck, Sideband)"]];
const scrUp=id=>id==="S"?"":id.lastIndexOf(".")>1?id.slice(0,id.lastIndexOf(".")):"S";
let scr="S";
function showScr(id){const me=SCR.find(x=>x[0]===id)||SCR[0];scr=me[0];document.body.classList.add("win");
  document.getElementById("swtitle").textContent=scr+"  "+me[1];
  const up=document.getElementById("swup");up.style.display=scr==="S"?"none":"";up.textContent="Back to "+scrUp(scr);
  document.getElementById("smenu").innerHTML=SCR.filter(x=>scrUp(x[0])===scr).map(x=>`<button data-go="${x[0]}"><b>${x[0]}</b>${x[1]}<span>${x[2]}</span></button>`).join("");
  document.querySelectorAll("[data-s]").forEach(e=>e.classList.toggle("on",e.dataset.s===scr));document.getElementById("setwin").scrollTop=0;setupShown();}
document.getElementById("smenu").addEventListener("click",e=>{const b=e.target.closest("button");if(b&&b.dataset.go)showScr(b.dataset.go);});
document.getElementById("swup").onclick=()=>showScr(scrUp(scr)||"S");
document.querySelectorAll('[data-s="S.0"]').forEach(e=>e.classList.add("on"));  // without a plan the list of rooms is the page itself
// The rooms waiting for the office. "Hold to answer" on a waiting room answers its call from this PC: the office speaks
// while it is held (as "Hold to talk" for that room), the room's call is closed by the office's voice and the teacher
// answers back with TALK, heard on the office unit. Not for a silent help call: nothing may be heard in that room.
// The list is only built anew when the rooms in it change, so a held button is not taken away by the 2 s refresh.
let qSig=null,ansHeld=false;
function drawQueue(q){const e=document.getElementById("queue"),sig=q.map(w=>w.room+(w.silent?"s":w.urgent?"u":"q")).join(",");
  if(sig!==qSig&&!ansHeld){qSig=sig;
    e.innerHTML=q.length?'<div class="floor">Waiting for the office</div><div class="grid">'+q.map((w,i)=>
      `<div class="room ${w.silent||w.urgent?"bad":"call"}" data-q="${w.room}"><b>${i+1}. Room ${w.room}</b><div class="st">${w.silent?"SILENT HELP CALL":w.urgent?"HELP NEEDED":"question"}</div><div class="d"></div>${w.silent?"":`<button class="qans" data-ans="${w.room}">Hold to answer</button>`}</div>`).join("")+"</div>":"";
    e.querySelectorAll("[data-ans]").forEach(b=>{const room=+b.dataset.ans;
      b.addEventListener("pointerdown",async ev=>{ev.preventDefault();try{b.setPointerCapture(ev.pointerId)}catch(x){}if(talking)return;ansHeld=true;b.classList.add("hot");
        const c=document.querySelector('.room[data-room="'+room+'"]');if(c&&!c.classList.contains("sel"))c.click();
        if(!selRoom||selRoom.room!==room)selRoom={room:room,group:0};planOne=true;planMany=false;document.getElementById("tkind").value="room";updTarget();
        await startTalk();if(!ansHeld)stopTalk();});
      for(const n of ["pointerup","pointercancel","lostpointercapture"])b.addEventListener(n,()=>{if(!ansHeld)return;ansHeld=false;b.classList.remove("hot");stopTalk();qSig=null;});});}
  for(const w of q){const d=e.querySelector('[data-q="'+w.room+'"] .d');if(d)d.textContent="waiting "+w.wait_s+" s";}}
function drawZones(zs){const sig=JSON.stringify(zs);if(sig===zoneSig)return;zoneSig=sig;const s=document.getElementById("tkind");
  [...s.querySelectorAll("option[data-z]")].forEach(o=>o.remove());
  for(const z of zs){const o=document.createElement("option");o.value="zone:"+z.n;o.dataset.z="1";o.textContent="Zone "+z.n+": "+z.name+" ("+z.rooms+")";s.appendChild(o);}
  document.getElementById("zlist").innerHTML=zs.length?"<table>"+zs.map(z=>`<tr><td><b>Zone ${z.n}</b></td><td>${esc(String(z.name))}</td><td>rooms ${esc(String(z.rooms))}</td><td><button data-zn="${z.n}" data-zname="${esc(String(z.name))}" data-zrooms="${esc(String(z.rooms))}">Change</button><button data-zdel="${z.n}">Remove</button></td></tr>`).join("")+"</table>"
    :'<div class="mute">No zones yet. Zones must be ticked under Options.</div>';}
document.getElementById("zlist").addEventListener("click",e=>{const d=e.target.dataset;
  if(d.zdel&&confirm("Remove zone "+d.zdel+" on all units?"))both("zone "+d.zdel+" off");
  if(d.zn){document.getElementById("zn").value=d.zn;document.getElementById("zname").value=d.zname;document.getElementById("zrooms").value=d.zrooms;document.getElementById("zname").focus();}});
const val=id=>document.getElementById(id).value.trim();
document.getElementById("ofcset").onclick=()=>{const l=["ofc","ofc2","ofc3","ofc4"].map(val).filter(x=>x);if(val("ofc")&&confirm("Office units, in order: "+l.join(", ")+". Save on all units?"))both("office "+l.join(" "));};
document.getElementById("ofcfill").onclick=()=>{const o=lastSchool.offices||[];["ofc","ofc2","ofc3","ofc4"].forEach((id,i)=>document.getElementById(id).value=o[i]||"");};
document.getElementById("qset").onclick=()=>{if(val("q1")&&val("q2"))both("quiet "+val("q1")+" "+val("q2")+" "+(val("qdb")||"-12"));};
document.getElementById("qoff").onclick=()=>both("quiet off");
document.getElementById("zset").onclick=()=>{if(val("zn")&&val("zname")&&val("zrooms"))both("zone "+val("zn")+" "+val("zname")+" "+val("zrooms"));};
document.getElementById("zdel").onclick=()=>{if(val("zn"))both("zone "+val("zn")+" off");};
function selCmd(c){if(!selRoom){out("Click a room on the plan first.");return;}sendTo(String(selRoom.room),c);}
document.getElementById("selmute").onclick=()=>selCmd("mute 30");document.getElementById("selunmute").onclick=()=>selCmd("mute off");
document.getElementById("dnd45").onclick=()=>selCmd("dnd 45");
document.getElementById("dndoff").onclick=()=>selCmd("dnd off");
document.getElementById("helpclr").onclick=()=>selCmd("callofc off");

// ---- Emergency, event log, nightly self-check (R3.1) --------------------------------------------
// Starting an emergency takes two presses of the same button, at least 0.7 s apart (a double click does nothing): the first
// arms it for 6 s and says so, the second starts it on every unit.
let armK="",armAt=0,armT=0;
function disarm(){armK="";clearTimeout(armT);document.querySelectorAll(".empanel .em").forEach(b=>{b.classList.remove("armed");b.textContent=b.dataset.l;});
  document.getElementById("emnote").textContent="To start one, press its button, then press it again. All clear needs the password.";}
async function emerg(b){const kind=b.dataset.k;
  if(armK!==kind){disarm();armK=kind;armAt=Date.now();b.classList.add("armed");b.textContent="Press again: "+b.dataset.l;
    document.getElementById("emnote").textContent="Press "+b.dataset.l+" again within 6 seconds to start it on every unit.";armT=setTimeout(disarm,6000);return;}
  if(Date.now()-armAt<700)return;disarm();
  const r=await cmd("emergency "+kind+" all");out("> emergency "+kind+"   ("+r+")");tick();}
document.querySelectorAll(".empanel .em").forEach(b=>b.onclick=()=>emerg(b));
document.getElementById("eclear").onclick=()=>{const p=prompt("Web password, to end the emergency on every unit");if(p!==null)allClear(p,t=>alert(t));};
let logN=0,logRows=[];
function esc(s){return s.replace(/[&<>]/g,ch=>({"&":"&amp;","<":"&lt;",">":"&gt;"}[ch]));}
function drawLog(){const k=document.getElementById("lkind").value;
  const rows=logRows.filter(e=>k==="all"||(k===""?e.kind<2:e.kind===+k)).slice().reverse();
  document.getElementById("log").innerHTML=rows.length?"<table>"+rows.map(e=>`<tr><td class="mute" style="white-space:nowrap;padding-right:10px">${
    e.utc?new Date(e.utc*1000).toLocaleString():"+"+e.up_s+" s"}</td><td>${e.kind===0?"<b>"+esc(e.text)+"</b>":esc(e.text)}</td></tr>`).join("")+"</table>"
    :'<span class="mute">Nothing yet.</span>';}
async function pollLog(){
  try{const r=await fetch(location.origin+"/api/log?since="+logN,{cache:"no-store"});if(!r.ok)return;const j=await r.json();
    if(j.next<logN)logRows=[];
    for(const e of j.events)logRows.push(e);logN=j.next;if(logRows.length>200)logRows=logRows.slice(-200);drawLog();}catch(e){}
}
document.getElementById("lkind").onchange=drawLog;pollLog();setInterval(pollLog,3000);
document.getElementById("scset").onclick=async()=>{const t=document.getElementById("sctime").value;if(!t)return;await cmd("selfcheck "+t);sendTo("all","selfcheck "+t);};
document.getElementById("cwset").onclick=()=>{const n=+document.getElementById("cwmin").value;if(n>=1&&n<=60)both("consolewatch "+n);};
document.getElementById("cwoff").onclick=()=>both("consolewatch off");
// Volume limits and the parts of each emergency sequence: school-wide settings kept on every unit ("vollimit", "seq").
gid("vset").onclick=()=>{const lo=+gid("vlo").value,hi=+gid("vhi").value;
  if(!(lo>=-40&&hi<=12&&lo<=hi)){gid("vnow").textContent="Type two numbers from -40 to 12, the lowest first.";return;}both("vollimit "+lo+" "+hi);};
gid("voff").onclick=()=>both("vollimit off");
// ---- Radio messages: the office's LXMF address (S.7). The settings are saved on this office unit, which sends them to all. ----
let lxSig="";
function drawLx(x){if(!x){gid("lxnow").textContent="This office unit's firmware has no radio messages yet.";return;}
  const sig=JSON.stringify(x);if(sig===lxSig)return;lxSig=sig;
  gid("lxnow").textContent=!x.on?"Now: off.":!x.addr?"On, but there is no address yet: the units need their network key first.":!x.speaker?"On, but no intercom with a working radio is the building's radio.":
    "Now: on. Messages go through "+(x.me?"this unit":"room "+x.speaker)+", the building's radio."+(x.clock?"":" It is waiting for the clock.");
  gid("lxaddr").textContent=x.addr||"-";if(document.activeElement!==gid("lxname"))gid("lxname").value=x.name||"";
  gid("lxto").innerHTML=x.to.length?"<table>"+x.to.map(c=>`<tr><td><b>${esc(c.n||"(no name)")}</b></td><td><code>${c.a}</code></td><td>${c.heard===true?"heard on the air"+(c.as?" as "+esc(c.as):""):c.heard===false?"NOT HEARD YET":""}</td><td><button data-lxdel="${c.a}">Remove</button></td></tr>`).join("")+"</table>":'<div class="mute">No contacts yet.</div>';
  const s=gid("lxwho"),was=s.value;s.innerHTML='<option value="all">All contacts</option>'+x.to.map(c=>`<option value="${c.a}">${esc(c.n||c.a.slice(0,8))}</option>`).join("");
  if([...s.options].some(o=>o.value===was))s.value=was;
  gid("lxtext").maxLength=x.max||200;
  gid("lxin").innerHTML=x.in.length?x.in.slice().reverse().map(m=>`<div class="prow"><b>${esc(m.n)}</b>${m.v?"":" (NOT VERIFIED)"} <span class="mute">${m.t?new Date(m.t*1000).toLocaleString():""}</span><br>${esc(m.x)}</div>`).join(""):'<div class="mute">Nothing received yet.</div>';
  gid("lxsent").innerHTML=x.sent.slice().reverse().map(t=>'<div class="mute">'+esc(t)+"</div>").join("");}
async function lxDo(c){const r=await cmd(c);out("> "+c+"   ("+r.split("\n")[0]+")");lxSig="";return r;}
gid("lxon").onclick=()=>lxDo("lxmf on");
gid("lxoff").onclick=()=>{if(confirm("Switch radio messages off on all units?"))lxDo("lxmf off");};
gid("lxnameset").onclick=()=>{if(val("lxname"))lxDo("lxmf name "+val("lxname"));};
gid("lxadd").onclick=()=>{const a=val("lxa").replace(/[<>\s]/g,"").toLowerCase();
  if(!/^[0-9a-f]{32}$/.test(a)){gid("lxres").textContent="An address is 32 digits and letters a to f. The radio shows it, often between < and >.";return;}
  lxDo("lxmf add "+a+" "+val("lxn"));gid("lxa").value="";gid("lxn").value="";};
gid("lxto").addEventListener("click",e=>{const a=e.target.dataset.lxdel;if(a&&confirm("Remove this contact on all units?"))lxDo("lxmf remove "+a);});
gid("lxsend").onclick=async()=>{const t=val("lxtext");if(!t)return;const r=await cmd("lxmf send "+gid("lxwho").value+" "+t);gid("lxres").textContent=r;if(r.indexOf("on its way")===0)gid("lxtext").value="";};
gid("lxtest").onclick=async()=>{gid("lxres").textContent=await cmd("lxmf test");};
gid("lxann").onclick=async()=>{gid("lxres").textContent=await cmd("lxmf announce");};
const SEQK=[["lockdown","Lockdown"],["evacuate","Evacuate"],["shelter","Shelter in place"]],SEQP=[["sound","Signal and spoken message"],["camera","Open the camera"],["light","Flash the alarm light"]];
let seqSig="";
function drawSeq(q){if(!q||q.length!==3)return;const sig=q.join();if(sig===seqSig)return;seqSig=sig;
  gid("seqt").className="";gid("seqt").innerHTML="<table><tr><td></td>"+SEQP.map(x=>"<td><b>"+x[1]+"</b></td>").join("")+"</tr>"+SEQK.map((k,i)=>"<tr><td><b>"+k[1]+"</b></td>"+
    SEQP.map((x,b)=>`<td><label><input type="checkbox" data-k="${k[0]}" data-p="${x[0]}" ${q[i]&(1<<b)?"checked":""}> on</label></td>`).join("")+"</tr>").join("")+"</table>";}
gid("seqt").addEventListener("change",async e=>{const d=e.target.dataset;if(!d.k)return;
  if(!e.target.checked&&d.p==="sound"&&!confirm("Switch the signal and spoken message OFF for "+d.k+" on every unit? Rooms would only see the display and lights.")){e.target.checked=true;return;}
  await both("seq "+d.k+" "+d.p+(e.target.checked?" on":" off"));seqSig="";});
document.getElementById("scoff").onclick=async()=>{await cmd("selfcheck off");sendTo("all","selfcheck off");};

// ---- Talk from this PC's microphone -------------------------------------------------------------
// The page captures the mic, converts it to 16 kHz 16-bit mono and posts ~100 ms at a time (in order)
// to /api/talk; the unit sends it as an office all-call. Browsers only allow the mic on HTTPS pages or
// localhost: see the office guide for the office PC setting.
let ctx=null,stream=null,src=null,proc=null,talking=false,chunks=[],have=0,busy=false,pos=0;
// Who hears you: everyone, the room picked by clicking its card (all units of its group, e.g. the gym), or its floor.
let selRoom=null,to="all",toText="everyone",planOne=false,planMany=false;
function updTarget(){
  const k=document.getElementById("tkind").value;
  if(k.startsWith("zone:")){to=k;toText="zone "+k.slice(5);}
  else if(k!=="all"&&!selRoom){to="all";toText="everyone (click a room first)";}
  else if(k==="room"){const grp=selRoom.group&&!planOne&&(selRoom.group!==selRoom.room||planMany);  // the plan can pick one intercom of a group, or all of it
    to=grp?"group:"+selRoom.group:"room:"+selRoom.room;toText=grp?"room group "+selRoom.group:"room "+selRoom.room;}
  else if(k==="floor"){const f=Math.floor(selRoom.room/100);to="floor:"+f;toText="floor "+f;}
  else{to="all";toText="everyone";}
  document.getElementById("selnote").innerHTML=selRoom?"<b>Room "+selRoom.room+"</b> is selected.":"<b>No room selected.</b> Click a room on the plan or in the list.";
  document.getElementById("talk").textContent=to==="all"?"Hold to speak to all rooms":"Hold to call "+toText.replace(" (click a room first)","");
  if(!talking&&k!=="all"&&!k.startsWith("zone:")&&!selRoom)setState("Click a room to pick it.","st");
}
document.getElementById("rooms").addEventListener("click",e=>{
  const c=e.target.closest(".room");if(!c||talking)return;
  selRoom={room:+c.dataset.room,group:+c.dataset.group};planOne=planMany=false;
  if(document.getElementById("tkind").value==="all")document.getElementById("tkind").value="room";
  document.querySelectorAll(".room.sel").forEach(x=>x.classList.remove("sel"));c.classList.add("sel");updTarget();});
document.getElementById("tkind").addEventListener("change",updTarget);
// a dot clicked on the floor plan picks its room, as clicking its card does
// Floor plan (/floorplan.js): click a room = pick it (as clicking its card); hold = talk to it while held;
// double-click = ring it (it chimes and blinks for 10 s; the teacher answers with TALK, heard on this unit).
function planSel(info){const u=info.units[0];
  if(!u){setState("No unit in room "+info.room+" yet.","st");return false;}
  const c=document.querySelector('.room[data-room="'+u.room+'"]');if(c&&!c.classList.contains("sel"))c.click();planOne=!!info.one;planMany=info.units.length>1&&info.units.every(x=>x.group===u.group);updTarget();return true;}
let planHolding=false;
window.onPlanPick=info=>{planSel(info);};
window.onPlanHold=async info=>{if(talking||!planSel(info))return;planHolding=true;
  document.getElementById("tkind").value="room";updTarget();await startTalk();if(!planHolding)stopTalk();};
window.onPlanHoldEnd=()=>{planHolding=false;stopTalk();};
// the plan's "whole building" button: talk to everyone while it is held
window.onPlanAll=async on=>{if(!on){planHolding=false;stopTalk();return;}if(talking)return;planHolding=true;
  document.getElementById("tkind").value="all";updTarget();await startTalk();if(!planHolding)stopTalk();};
window.onPlanRing=async info=>{if(!planSel(info))return;
  for(const u of info.units){const r=await cmd("send "+u.room+" ring "+lastSchool.self);out("> "+u.room+" ring   ("+r+")");}
  setState("Ringing room "+info.room+" for 10 s: the teacher answers with TALK, heard on this office unit.","st");};
// Setup opens with the unit's web password, checked by the unit, as a window over the page (showScr). "Close window" and
// "Return to normal operation" leave Setup; so does loading the page anew. Some Setup work is done on the plan itself (moving
// dots): the window then gets out of the way and "Back to the Setup window" brings it back.
// Whenever the page is not as it normally is (Setup open, a room picked, a floor scrolled away), a countdown shows at the
// bottom centre (and in the Setup window's bar). 1 minute without a click, a key or a mouse move and the page goes back to
// its normal screen by itself (goHome): Setup closed, nothing picked, every floor scrolled back to its start.
function setupShown(){const on=document.body.classList.contains("setup"),win=document.body.classList.contains("win");
  document.getElementById("setupbtn").textContent=on?"Return to normal operation":"Open setup";
  document.getElementById("setupwin").style.display=on&&!win?"":"none";
  document.getElementById("setupnote").textContent=on&&!win?"Setup is open: the plan tools are above.":"";}
document.getElementById("setupbtn").onclick=async()=>{
  if(document.body.classList.contains("setup")){setupLock();return;}
  const box=document.getElementById("setuppw"),pw=box.value;box.value="";
  if(!pw){document.getElementById("setupnote").textContent="Type the setup password first.";box.focus();return;}
  try{const r=await fetch(location.origin+"/api/status",{cache:"no-store",headers:{Authorization:"Basic "+btoa("admin:"+pw)}});
    if(r.ok){usedT=Date.now();document.body.classList.add("setup");showScr("S");}
    else document.getElementById("setupnote").textContent=r.status===429?"Too many wrong passwords: wait 30 seconds.":"Wrong password.";
  }catch(e){document.getElementById("setupnote").textContent="Could not check the password.";}};
document.getElementById("setuppw").addEventListener("keydown",e=>{if(e.key==="Enter")document.getElementById("setupbtn").click();});
function setupLock(){document.body.classList.remove("setup","win");setupShown();if(window.planApi&&window.planApi.endSetup)window.planApi.endSetup();}
function winHide(){document.body.classList.remove("win");setupShown();}  // work on the plan: the window gets out of the way
document.getElementById("swclose").onclick=setupLock;document.getElementById("setupwin").onclick=()=>showScr(scr);
let usedT=Date.now();for(const ev of ["pointerdown","pointermove","keydown","input","wheel"])document.addEventListener(ev,()=>{usedT=Date.now();},{passive:true,capture:true});
window.onPlanUnpick=()=>{selRoom=null;planOne=planMany=false;document.getElementById("tkind").value="all";document.querySelectorAll(".room.sel").forEach(x=>x.classList.remove("sel"));updTarget();};
function notHome(){const P=window.planApi,x=document.getElementById("extras");
  return document.body.classList.contains("setup")||!!document.getElementById("aed")||!!(P&&P.isHome&&!P.isHome())||(x&&x.scrollTop>2)||window.scrollY>2;}
function goHome(){const ed=document.querySelector('#aed [data-do="done"]');if(ed)ed.click();
  if(document.body.classList.contains("setup"))setupLock();document.body.classList.remove("win");
  if(window.planApi&&window.planApi.home)window.planApi.home();window.onPlanUnpick();const x=document.getElementById("extras");if(x)x.scrollTop=0;window.scrollTo(0,0);}
const IDLE_S=60;
setInterval(()=>{const nh=notHome(),left=Math.max(0,IDLE_S-Math.floor((Date.now()-usedT)/1000)),
    t=nh?"Reset screens in "+Math.floor(left/60)+" minutes and "+(left%60)+" seconds":"",e=document.getElementById("idle");
  e.textContent=t;e.style.display=nh&&!document.body.classList.contains("win")?"block":"none";document.getElementById("swidle").textContent=t;
  if(nh&&left<=0&&!talking&&!recOn&&!recBusy)goHome();},1000);  // not while TALK is held or a message is recorded or played
function setState(t,cls){const e=document.getElementById("tstate");e.textContent=t;e.className=cls||"mute";}
async function startTalk(){
  if(talking)return;
  if(!window.isSecureContext){setState("The browser blocks the microphone on this address (needs HTTPS): see the office guide.","st bad");return;}
  try{
    stream=stream||await navigator.mediaDevices.getUserMedia({audio:{channelCount:1,echoCancellation:true,noiseSuppression:true,autoGainControl:true}});
    ctx=ctx||new AudioContext();await ctx.resume();
    src=ctx.createMediaStreamSource(stream);proc=ctx.createScriptProcessor(2048,1,1);
    const step=ctx.sampleRate/16000;pos=0;
    proc.onaudioprocess=e=>{
      if(!talking)return;
      const f=e.inputBuffer.getChannelData(0);const out=[];let peak=0;
      for(;pos<f.length;pos+=step){  // 48 kHz (or 44.1) -> 16 kHz: average the samples in each step
        const a=Math.floor(pos),b=Math.min(f.length,Math.floor(pos+step));let s=0,n=0;
        for(let i=a;i<b;i++){s+=f[i];n++;}const v=n?s/n:f[a];peak=Math.max(peak,Math.abs(v));
        out.push(Math.max(-32767,Math.min(32767,Math.round(v*32767))));}
      pos-=f.length;
      chunks.push(Int16Array.from(out));have+=out.length;
      document.getElementById("tmeter").style.width=Math.min(100,peak*140)+"%";
      if(have>=1600)send();};
    src.connect(proc);proc.connect(ctx.destination);
    talking=true;document.getElementById("talk").classList.add("on");setState((to==="all"?"TALKING to ":"CALLING ")+toText+(to==="all"?"":" (it hears a chime; it answers on the office unit)"),"st bad");
  }catch(e){setState("No microphone: "+e.message,"st bad");}
}
function send(){
  if(busy||!have)return;
  let all=new Int16Array(have);let o=0;for(const c of chunks){all.set(c,o);o+=c.length;}chunks=[];have=0;
  // the unit takes 6000 samples (0.375 s) a post: after a slow post send that much and keep the rest, at most the newest 0.75 s
  if(all.length>6000){let rest=all.slice(6000);if(rest.length>12000)rest=rest.slice(rest.length-12000);chunks=[rest];have=rest.length;all=all.slice(0,6000);}
  const b=new Uint8Array(all.buffer);let s="";for(let i=0;i<b.length;i+=8192)s+=String.fromCharCode.apply(null,b.subarray(i,i+8192));
  busy=true;
  fetch(location.origin+"/api/talk?to="+encodeURIComponent(to),{method:"POST",headers:{"X-Intercom":"1","Content-Type":"text/plain"},body:btoa(s)})
    .then(r=>{if(!r.ok)setState("The unit refused the audio: "+r.status,"st bad");})
    .catch(()=>setState("Can't reach the unit","st bad"))
    .finally(()=>{busy=false;if(have>=1600||(!talking&&have))send();});
}
function stopTalk(){
  if(!talking)return;talking=false;send();
  if(proc){proc.disconnect();src.disconnect();proc=null;src=null;}
  document.getElementById("talk").classList.remove("on");document.getElementById("tmeter").style.width="0";
  setState("Uses this PC's microphone. Rooms answer on the office unit.","mute");
}
// ---- Record message: record once from this PC's microphone (60 s at most), listen to it here, then play it to all rooms.
// It goes out the same way as live talk (16 kHz, about 100 ms at a time). The recording stays in this page only.
let recOn=false,recBusy=false,recParts=[],recPcm=null,recNode=null,recSrc=null,recT0=0,recArm=0,recTick=0;
const recNote=t=>{gid("recnote").textContent=t;};
function recDraw(){const b=gid("recbtn");b.classList.toggle("on",recOn);b.textContent=recOn?"Stop recording":"Record message";
  gid("recbox").innerHTML=!recOn&&recPcm?`<button id="rechear">Listen</button><button id="recplay">Play to all rooms</button><button id="recdrop">Discard</button>`:"";
  if(gid("rechear")){gid("rechear").onclick=recHear;gid("recdrop").onclick=()=>{recPcm=null;recDraw();recNote("Record a message, listen to it, then play it to all rooms.");};
    gid("recplay").onclick=()=>{const p=gid("recplay");if(recBusy)return;
      if(!recArm||Date.now()-recArm>6000){recArm=Date.now();p.classList.add("armed");p.textContent="Press again: play to ALL rooms";setTimeout(()=>{if(gid("recplay")&&!recBusy){recArm=0;recDraw();}},6000);return;}
      if(Date.now()-recArm<700)return;recArm=0;recPlay();};}}
async function recStart(){
  if(talking||recBusy)return;
  if(!window.isSecureContext){recNote("The browser blocks the microphone on this address (needs HTTPS): see the office guide.");return;}
  try{stream=stream||await navigator.mediaDevices.getUserMedia({audio:{channelCount:1,echoCancellation:true,noiseSuppression:true,autoGainControl:true}});
    ctx=ctx||new AudioContext();await ctx.resume();recSrc=ctx.createMediaStreamSource(stream);recNode=ctx.createScriptProcessor(2048,1,1);
    const step=ctx.sampleRate/16000;let p=0;recParts=[];recPcm=null;
    recNode.onaudioprocess=e=>{if(!recOn)return;const f=e.inputBuffer.getChannelData(0),o=[];
      for(;p<f.length;p+=step){const a=Math.floor(p),b=Math.min(f.length,Math.floor(p+step));let s=0,n=0;for(let i=a;i<b;i++){s+=f[i];n++;}
        o.push(Math.max(-32767,Math.min(32767,Math.round((n?s/n:f[a])*32767))));}
      p-=f.length;recParts.push(Int16Array.from(o));};
    recSrc.connect(recNode);recNode.connect(ctx.destination);recOn=true;recT0=Date.now();recDraw();
    recTick=setInterval(()=>{const s=Math.floor((Date.now()-recT0)/1000);recNote("Recording: "+s+" s. Press Stop recording when done (60 s at most).");if(s>=60)recStop();},500);
  }catch(e){recNote("No microphone: "+e.message);}}
function recStop(){if(!recOn)return;recOn=false;clearInterval(recTick);if(recNode){recNode.disconnect();recSrc.disconnect();recNode=null;recSrc=null;}
  let n=0;for(const c of recParts)n+=c.length;const all=new Int16Array(n);let o=0;for(const c of recParts){all.set(c,o);o+=c.length;}recParts=[];
  recPcm=n>1600?all:null;recDraw();recNote(recPcm?"Recorded "+(n/16000).toFixed(1)+" s. Listen to it, then play it to all rooms.":"Nothing recorded.");}
function recHear(){if(!recPcm||!ctx)return;const b=ctx.createBuffer(1,recPcm.length,16000),d=b.getChannelData(0);for(let i=0;i<recPcm.length;i++)d[i]=recPcm[i]/32768;
  const s=ctx.createBufferSource();s.buffer=b;s.connect(ctx.destination);s.start();}
async function recPlay(){if(!recPcm||talking||recBusy)return;recBusy=true;recDraw();gid("tkind").value="all";updTarget();
  const secs=recPcm.length/16000,t0=Date.now();
  for(let o=0;o<recPcm.length;o+=1600){const c=recPcm.slice(o,o+1600);chunks.push(c);have+=c.length;send();
    recNote("Playing to all rooms: "+Math.min(secs,(o+1600)/16000).toFixed(0)+" of "+secs.toFixed(0)+" s");
    const wait=t0+(o+1600)/16-Date.now();if(wait>0)await new Promise(r=>setTimeout(r,wait));}
  send();recBusy=false;recDraw();recNote("Played to all rooms. It is still here: play it again or discard it.");}
gid("recbtn").onclick=()=>{if(recOn)recStop();else recStart();};
const tb=document.getElementById("talk");
tb.addEventListener("pointerdown",e=>{e.preventDefault();tb.setPointerCapture(e.pointerId);startTalk();});
for(const ev of ["pointerup","pointercancel","lostpointercapture"])tb.addEventListener(ev,stopTalk);
document.addEventListener("keydown",e=>{if(e.code==="Space"&&!e.repeat&&e.target===document.body){e.preventDefault();startTalk();}});
document.addEventListener("keyup",e=>{if(e.code==="Space")stopTalk();});
window.addEventListener("blur",stopTalk);
// ---- Commands to other units, and the timed events every unit keeps ------------------------------
async function cmd(text){  // runs a console command on this unit (e.g. "send all stats")
  const r=await fetch(location.origin+"/api/cmd",{method:"POST",headers:{"X-Intercom":"1","Content-Type":"text/plain"},body:text});
  return r.ok?await r.text():"error "+r.status;}
let replyN=0,replyTap=null;
let toastT=0;
function out(line,quiet){const o=document.getElementById("cout");o.textContent+=line+"\n";o.scrollTop=o.scrollHeight;
  if(quiet||!document.body.classList.contains("setup"))return;const t=document.getElementById("toast"),m=line.match(/^> (.*?)\s+\((.*)\)$/);
  t.textContent=m?m[1]+": "+m[2]:line;t.style.display="block";clearTimeout(toastT);toastT=setTimeout(()=>t.style.display="none",4000);}
async function pollReplies(){
  try{const r=await fetch(location.origin+"/api/replies?since="+replyN,{cache:"no-store"});const j=await r.json();
    for(const l of j.lines){out(l.from+": "+l.text,1);if(replyTap)replyTap(l)}replyN=j.next;}catch(e){}}
setInterval(pollReplies,1000);
async function sendTo(target,text){const r=await cmd("send "+target+" "+text);out("> "+target+" "+text+"   ("+r+")");return r;}
document.getElementById("csend").addEventListener("click",async()=>{
  const c=document.getElementById("cmd").value.trim();if(!c)return;
  let t="all";if(document.getElementById("ctarget").value==="sel"){if(!selRoom){out("click a room first");return;}t=String(selRoom.room);}
  await sendTo(t,c);document.getElementById("cmd").value="";});
document.getElementById("cmd").addEventListener("keydown",e=>{if(e.key==="Enter")document.getElementById("csend").click();});
// ---- Setup: devices, highlight areas, settings, backup ----------------------------------------------
let devSig="",devRead="",bkData=null;
function drawDevs(us){const P=window.planApi,sig=us.map(u=>u.unit+(P&&!P.placed(u)?"*":"")+(P&&P.hasArea(u.unit)?"a":"")+(u.online?"":"-")+(u.planned?"p":"")+u.group).join(",");
  if(sig===devSig)return;devSig=sig;const s=gid("dsel"),v=s.value;
  s.innerHTML=us.map(u=>`<option value="${u.unit}">${u.unit}${u.group!==u.room?" (room "+u.group+")":""}${P&&!P.placed(u)?" · NEW: not on the plan":""}${P&&P.hasArea(u.unit)?" · has an area":""}${u.planned?" · not installed yet":u.online?"":" · offline"}</option>`).join("");
  if(v)s.value=v;devInfo();}
window.onPlanSetup=()=>{devSig="";drawDevs(lastSchool.units);};
// Groups (S.3.1): devices that share a room and are called together. Which group a device is in is its own group= setting;
// the group's name is kept with the plan and shows on the plan's "Call entire ..." button.
function drawGroups(us){const G=grpAll(),by={};for(const u of us)if(u.group&&u.group!==u.room)(by[u.group]=by[u.group]||[]).push(u.unit);
  for(const n in G)by[n]=by[n]||[];const sig=JSON.stringify([by,G]);if(sig===grpSig)return;grpSig=sig;
  gid("glist").innerHTML=Object.keys(by).length?"<table>"+Object.keys(by).sort((a,b)=>a-b).map(n=>`<tr><td><b>Room ${esc(n)}</b></td><td>${esc(G[n]&&G[n].name||"(no name)")}</td><td>devices ${esc(by[n].join(", ")||"none yet")}</td>
<td><button data-gn="${esc(n)}" data-gname="${esc(G[n]&&G[n].name||"")}" data-gunits="${esc(by[n].join(","))}">Change</button><button data-gdel="${esc(n)}">Remove</button></td></tr>`).join("")+"</table>"
    :'<div class="mute">No groups yet.</div>';}
async function grpSave(n,name,list){const us=lastSchool.units,want=new Set(list),note=gid("gnote");let k=0;
  for(const u of us){if(u.planned||!u.online)continue;const inIt=want.has(String(u.unit));
    if(inIt&&u.group!==n){await devSend(u,["group="+n]);k++;}else if(!inIt&&u.group===n&&u.room!==n){await devSend(u,["group="+u.room]);k++;}}
  const G=grpAll();if(list.length)G[n]={name};else delete G[n];grpPut(G);
  const off=list.filter(x=>!us.some(u=>String(u.unit)===x&&u.online));
  note.textContent=(list.length?"Saved group "+n+".":"Removed group "+n+".")+(k?" "+k+" device"+(k>1?"s":"")+" told.":"")+(off.length?" Not online, so not told: "+off.join(", ")+".":"");tick();}
gid("gset").onclick=()=>{const n=Math.floor(+gid("gn").value),name=gid("gname").value.trim(),list=gid("gunits").value.split(/[\s,]+/).filter(x=>x);
  if(!(n>=1&&n<=999)||!name||list.length<2){gid("gnote").textContent="Give the room number, a name and at least two devices.";return;}
  if(confirm("Group \""+name+"\" in room "+n+": devices "+list.join(", ")+". Save?"))grpSave(n,name,list);};
gid("glist").addEventListener("click",e=>{const d=e.target.dataset;
  if(d.gdel&&confirm("Remove group "+d.gdel+"? Its devices go back to their own numbers."))grpSave(+d.gdel,"",[]);
  if(d.gn){gid("gn").value=d.gn;gid("gname").value=d.gname;gid("gunits").value=d.gunits;gid("gname").focus();}});
function devU(){return lastSchool.units.find(u=>String(u.unit)===gid("dsel").value);}
function devInfo(){const u=devU();gid("dinfo").textContent=u&&u.planned?"Added in Setup: not installed yet.":u?"address "+u.ip+" · "+(u.group&&u.group!==u.room?"in group "+u.group:"in no group")+" · firmware "+(u.fw||"?")+" · "+u.link+" · "+(u.online?"online":"offline"):"";}
const devSelf=u=>String(lastSchool.self)===String(u.unit);
function gather(ms){return new Promise(res=>{const got={};replyTap=l=>{got[l.from]=(got[l.from]?got[l.from]+"\n":"")+l.text;};setTimeout(()=>{replyTap=null;res(got);},ms);});}
async function devBackup(u){if(devSelf(u))return cmd("backup");const g=gather(2500);await sendTo(u.unit,"backup");return (await g)[u.unit]||"";}
const setLines=t=>String(t||"").split(/\r?\n/).map(l=>l.trim()).filter(l=>l&&l[0]!=="#"&&l.indexOf("=")>0);
async function devSend(u,lines){let n=0,long=0;
  for(const l of lines){if(l.length>560){long++;continue;}
    if(devSelf(u))out("> restore "+l.slice(0,60)+"   ("+await cmd("restore "+l)+")");else await sendTo(u.unit,"restore "+l);
    n++;await new Promise(r=>setTimeout(r,250));}
  return n+(n===1?" line":" lines")+" sent to "+u.unit+(long?"; "+long+" too long for the network: use that unit's own page":"")+".";}
gid("dsel").onchange=()=>{devInfo();gid("dtext").value="";devRead="";gid("dnote").textContent="";};
const toPlan=()=>window.scrollTo({top:0,behavior:"smooth"});  // the plan is the top of the page
gid("dplace").onclick=()=>{const u=devU();if(u&&window.planApi){window.planApi.place(u.unit);winHide();toPlan();}};
gid("dcrop").onclick=()=>{const u=devU();if(u&&window.planApi&&window.planApi.editAreas){winHide();window.planApi.editAreas(String(u.unit));}};
gid("aedit2").onclick=()=>gid("aedit").click();
gid("rmove").onclick=()=>{if(window.planApi&&window.planApi.move){winHide();window.planApi.move();}};
for(const [a,b] of [["xload","pload"],["xscale","pscale"],["xdel","pdel"]])gid(a).onclick=()=>{const t=gid(b);if(!t){alert("Load a floor plan on the main page first.");return;}if(a!=="xscale")winHide();t.click();};
const devRedraw=()=>{devSig="";drawDevs(lastSchool.units);if(window.planUpdate)planUpdate(lastSchool.units);};
gid("dadd").onclick=()=>{const P=window.planApi,n=Math.floor(+gid("dnew").value),note=gid("dadnote");if(!P||!P.addDev)return;
  if(!(n>=1&&n<=999)){note.textContent="Type a number from 1 to 999.";return;}
  if(lastSchool.units.some(u=>String(u.unit)===String(n))){note.textContent=n+" is already in the list.";return;}
  P.addDev(n);lastSchool.units.push(fakeDev(n));devRedraw();gid("dsel").value=String(n);devInfo();gid("dnew").value="";
  note.textContent="Added "+n+". Now press Put it on the plan.";};
gid("ddel").onclick=()=>{const u=devU(),P=window.planApi,note=gid("dadnote");if(!u||!P||!P.delDev)return;
  if(u.online){note.textContent=u.unit+" is online. Unplug it first: a device that is on comes back by itself.";return;}
  if(!confirm("Remove device "+u.unit+" from the list and the plan?"))return;
  P.delDev(u.unit,!u.planned);lastSchool.units=lastSchool.units.filter(x=>x!==u);devRedraw();note.textContent="Removed "+u.unit+".";};
gid("aedit").onclick=()=>{if(window.planApi&&window.planApi.editAreas){winHide();window.planApi.editAreas();}};
gid("dread").onclick=async()=>{const u=devU();if(!u)return;gid("dnote").textContent="Reading…";let t=await devBackup(u);if(t&&t.slice(-1)!==String.fromCharCode(10))t+=String.fromCharCode(10);devRead=t;gid("dtext").value=t;
  gid("dnote").textContent=t?"Change a line, then send the changed lines.":"No answer from "+u.unit+".";};
gid("dapply").onclick=async()=>{const u=devU();if(!u)return;if(!devRead){gid("dnote").textContent="Read its settings first.";return;}
  const old=new Set(setLines(devRead)),ch=setLines(gid("dtext").value).filter(l=>!old.has(l));
  if(!ch.length){gid("dnote").textContent="Nothing changed.";return;}
  gid("dnote").textContent="Sending…";gid("dnote").textContent=await devSend(u,ch);devRead=gid("dtext").value;};
gid("bksave").onclick=async()=>{const n=gid("bknote"),bt=gid("bksave"),was=bt.textContent;if(bt.disabled)return;
  // it takes several seconds (each device is asked in turn), so the button itself counts along and a bar fills
  const ask=lastSchool.units.filter(u=>u.online&&!devSelf(u)),tot=ask.length+3;let done=0;
  const show=t=>{bt.textContent=t;bt.style.background="linear-gradient(90deg,var(--okbg) "+Math.round(100*done/tot)+"%,transparent 0)";n.textContent=t+" Please wait: nothing is saved yet.";};
  bt.disabled=true;bt.style.minWidth=bt.offsetWidth+"px";
  const got={};replyTap=l=>{got[l.from]=(got[l.from]?got[l.from]+"\n":"")+l.text;};  // one device after another: all at once would overrun the reply list
  try{
  for(const u of ask){show("Asking device "+(done+1)+" of "+ask.length+"…");await cmd("send "+u.unit+" backup");await new Promise(r=>setTimeout(r,120));done++;}
  for(let k=0;k<3;k++){show("Waiting for the last answers…");await new Promise(r=>setTimeout(r,830));done++;}
  replyTap=null;got[String(lastSchool.self)]=await cmd("backup");
  }finally{replyTap=null;bt.disabled=false;bt.textContent=was;bt.style.background="";}
  const d=Object.assign({kind:"intercom-backup",v:1,saved:new Date().toISOString(),units:got,steps:stepsAll(),groups:grpAll()},window.planApi?window.planApi.data():{});
  const name="intercom-backup-"+d.saved.slice(0,10)+".json",a=document.createElement("a");
  a.href=URL.createObjectURL(new Blob([JSON.stringify(d)],{type:"application/json"}));a.download=name;a.click();
  const miss=lastSchool.units.filter(u=>!got[u.unit]).map(u=>u.unit);
  n.textContent="Saved "+name+": the plan, the dots, the device and room areas and the settings of "+Object.keys(got).length+" devices."+(miss.length?" No answer from: "+miss.join(", ")+".":"")+" No passwords or keys are in it.";};
window.setupRestoreText=t=>{const n=gid("bknote");let d=null;try{d=JSON.parse(t);}catch(e){}
  if(!d||d.kind!=="intercom-backup"){n.textContent="That is not an intercom backup file.";return;}
  const day=String(d.saved).slice(0,10);if(!confirm("Replace the plan, dots and areas in this browser with the backup of "+day+"?"))return;
  if(window.planApi)window.planApi.restore(d);bkData=d;devSig="";
  if(d.steps){try{localStorage.setItem("icSteps1",JSON.stringify(d.steps));}catch(e){}stVer++;stepsShow();}
  if(d.groups)grpPut(d.groups);
  gid("bkunit").innerHTML=Object.keys(d.units||{}).sort((a,b)=>a-b).map(k=>"<option>"+esc(k)+"</option>").join("");
  n.textContent="Plan, dots and areas restored from the backup of "+day+". Device settings are not sent by themselves: pick a device on the line above and send it its saved settings.";};
gid("bkload").onclick=()=>{const f=Object.assign(document.createElement("input"),{type:"file",accept:".json"});
  f.onchange=()=>{if(!f.files[0])return;const rd=new FileReader();rd.onload=()=>window.setupRestoreText(rd.result);rd.readAsText(f.files[0]);};f.click();};
gid("bkunitgo").onclick=async()=>{const k=gid("bkunit").value,n=gid("bknote");if(!bkData||!k){n.textContent="Restore from a backup file first.";return;}
  const u=lastSchool.units.find(x=>String(x.unit)===k);if(!u||!u.online){n.textContent="Device "+k+" is not online. Set its number on the device first.";return;}
  if(!confirm("Send the saved settings to device "+k+"?"))return;n.textContent="Sending…";n.textContent=await devSend(u,setLines(bkData.units[k]));};
const DAYS={"mon-fri":"Monday to Friday",daily:"every day",weekend:"weekend"};
async function loadSched(){const txt=await cmd("sched"),rows=[],rest=[];let off=[],skip="";
  for(const l of txt.split("\n")){const m=l.match(/^(\d+)\. (\d\d:\d\d) (\S+) (\S+) (\S+)(?: (\d+))?$/);
    if(m)rows.push(`<tr><td><b>${m[2]}</b></td><td>${DAYS[m[3]]||esc(m[3])}</td><td>${esc(m[4])}</td><td>${m[5]==="all"?"everyone":esc(m[5])+" "+m[6]}</td><td><button data-del="${m[1]}" data-t="${m[2]}">Delete</button></td></tr>`);
    else if(l.startsWith("days off:"))off=l.slice(9).trim().split(/\s+/);else if(l.startsWith("skipping "))skip=l.slice(9).trim();
    else if(l.trim()&&l.trim()!=="no timed events")rest.push(l.trim());}
  gid("schedt").innerHTML=(rows.length?"<table>"+rows.join("")+"</table>":'<div class="mute">No bells yet. Add the first one below.</div>')+'<div class="mute">'+esc(rest.join(" · "))+"</div>";
  gid("offlist").innerHTML=(skip?'<div class="prob"><b>No bells today</b> ('+esc(skip)+").</div>":"")+
    (off.length?"<div>Days off: "+off.map(d=>`<span class="chip">${esc(d)}<button data-off="${esc(d)}" title="Remove this day off">×</button></span>`).join("")+"</div>":'<div class="mute">No days off set.</div>');}
document.getElementById("schedt").addEventListener("click",e=>{const d=e.target.dataset;if(d.del&&confirm("Delete the "+d.t+" bell on all units?"))schedAll("sched del "+d.del);});
document.getElementById("offlist").addEventListener("click",e=>{const d=e.target.dataset;if(d.off)schedAll("dayoff del "+d.off);});
// ---- Installer tests: need the tests password if one is set on the unit (USB: testpass) -----------
let lastSchool={units:[]},testPw=null;
async function testCmd(text){
  if(lastSchool.tests_locked&&testPw===null){const p=prompt("Tests password");if(p===null)return null;testPw=p;}
  const r=await cmd("tests "+(testPw||"-")+" "+text);
  if(r.indexOf("password")>=0)testPw=null;
  out("> "+text+"   ("+r+")");return r;}
async function coupleTest(open){
  const rooms=lastSchool.units.filter(u=>u.online).map(u=>u.room);
  if(rooms.length<2){out("coupling test: needs at least two units online");return;}
  if(!confirm(`Coupling test with the doors ${open?"OPEN":"CLOSED"}: every unit plays a short sweep in turn, about ${rooms.length+2} s. The rooms must be quiet. Start?`))return;
  const c="couple run 1 auto "+rooms.join(",")+(open?" open":" closed");
  const r=await testCmd("send all "+c);if(r===null||r.indexOf("sent")<0)return;
  await testCmd(c);
  setTimeout(async()=>{out("this unit: "+await cmd("couple"));sendTo("all","couple");},(rooms.length+3)*1000);}
document.getElementById("tclosed").addEventListener("click",()=>coupleTest(false));
document.getElementById("topen").addEventListener("click",()=>coupleTest(true));
document.getElementById("tcal").addEventListener("click",async()=>{
  if(!selRoom){out("auto-tune: click a room first");return;}
  if(!confirm(`Auto-tune room ${selRoom.room}: its unit plays a 2-second noise burst. The room should be quiet. Start?`))return;
  testCmd(String(selRoom.room)===lastSchool.self?"cal":"send "+selRoom.room+" cal");});
async function schedAll(text){await sendTo("all",text);setTimeout(loadSched,1500);}
document.getElementById("sadd").addEventListener("click",()=>{
  const w=document.getElementById("swho").value;let who="";
  if(w!=="all"){if(!selRoom){out("click a room first");return;}who=w==="room"?" room "+selRoom.room:" floor "+Math.floor(selRoom.room/100);}
  schedAll("sched add "+document.getElementById("stime").value+" "+document.getElementById("sdays").value+" "+document.getElementById("ssound").value+who);});
document.getElementById("sskip").addEventListener("click",()=>schedAll("skip today"));
document.getElementById("sresume").addEventListener("click",()=>schedAll("skip off"));
document.getElementById("soffadd").addEventListener("click",()=>{const d=document.getElementById("soff").value;if(d)schedAll("dayoff add "+d);});
loadSched();
if(location.hash==="#test-plan"){  // video: a demo plan; hold room 214 for 4 s (talk), then double-click it (ring)
  const go=setInterval(()=>{if(!window.planTest||lastSchool.units.filter(u=>u.online).length<4)return;clearInterval(go);
    planUpdate(lastSchool.units);planTest.demo();document.getElementById("plan").scrollIntoView();
    setTimeout(()=>planTest.press(214,4000),2500);setTimeout(()=>planTest.dbl(214),9500);},300);}
{const m=location.hash.match(/^#test-talk(?:-(\d+))?$/);  // scripted checks / videos: talk N s (default 4)
 if(m){setTimeout(startTalk,1500);setTimeout(stopTalk,1500+1000*(+m[1]||4));}}
</script><script src="/floorplan.js"></script></body></html>)PAGE";
}

}  // namespace ic
