// Floor plan map for the school page (/floorplan.js). The office loads the school's DXF floor plan in the
// browser; the script draws each floor (layers that carry room-number labels) and puts every unit on its
// room, coloured by its status, refreshed with the room grid. The DXF and the unit positions stay in that
// browser's local storage only: they are never sent to the unit (and so never end up in the firmware or
// its repository). A unit's dot is put just inside its room's door, the door nearest the middle of the
// building (intercoms hang by the door). Units that share a room (their number or their group is that room:
// the gym's four) go to doors far apart, and the room gets an "Entire ..." button in its middle for all of
// them. Other units are placed by clicking: pick the unit, then click the map ("Move dots" rearranges them).
// Click a room to pick it; with the school page's hooks, hold a room to talk to it and double-click it to ring it.
#include "WebUi.h"

namespace ic {

const char* floorPlanJs() {
    return R"JS((function(){
"use strict";
const KP="icPlan2",KU="icPlace1",KF="icPlanFloor",KA="icArea1",KR="icRoomArea1",KN="icDevs1";
const st=document.createElement("style");
st.textContent=`#plan{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:10px 12px;margin:0 0 16px}
#plan .bar{display:flex;flex-wrap:wrap;gap:6px 10px;align-items:center}#plan .bar b{font-size:15px}
#plan button{font:13px system-ui,sans-serif;padding:4px 10px;border-radius:6px;border:1px solid var(--line);background:var(--card);color:var(--ink);cursor:pointer}
#plan button.sel{border-color:var(--call);background:var(--callbg);color:var(--call);font-weight:600}
#plan .tabs{display:flex;flex-wrap:wrap;gap:6px;margin:8px 0 6px}#plan .hint{font-size:13px;color:var(--mute);margin:4px 0}
#plan svg{display:block;cursor:crosshair}#plan .pv{overflow:auto;background:var(--bg);scrollbar-width:thin;max-height:72vh}
#plan .wall{fill:none;stroke:var(--mute);stroke-linecap:round}#plan .lbl{fill:var(--mute)}
#plan .dot{stroke:var(--card);cursor:pointer}#plan .ppl{fill:#111;stroke:#fff;pointer-events:none}#plan .area{fill:var(--call);fill-opacity:0;stroke:var(--call);stroke-opacity:0;cursor:pointer}body.setup #plan .area{fill-opacity:.1;stroke-opacity:.55}body #plan .area.on{fill-opacity:.36;stroke-opacity:.55}#plan .num{fill:#fff;font-weight:700;pointer-events:none}
#plan .ok{fill:var(--ok)}#plan .plan{fill:var(--mute)}#plan .warn{fill:var(--warn)}#plan .bad{fill:var(--bad)}#plan .call{fill:var(--call)}#plan .talk{fill:#d4a800}:root{--emerg:#b71c1c}#plan .emerg{fill:var(--emerg)}
#plan .dot.emerg{animation:pemerg 1s steps(2,jump-none) infinite}@keyframes pemerg{to{fill:#ff8a80}}
#plan .chip{font-size:13px;padding:2px 8px}
#pact{position:fixed;z-index:20;display:none;gap:8px;align-items:center;white-space:nowrap;width:max-content;max-width:calc(100vw - 12px);background:var(--card);color:var(--ink);border:2px solid var(--call);border-radius:10px;padding:8px 10px;box-shadow:0 6px 20px rgba(0,0,0,.3);font:15px system-ui,sans-serif}
#pact button{font:600 14px system-ui,sans-serif;padding:7px 12px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--ink);cursor:pointer;touch-action:none}
#pact button.big{border:2px solid var(--call);color:var(--call)}#pact button.sel{background:var(--call);color:#fff}
#plan .dot.call{animation:pcall 1s steps(2,jump-none) infinite}@keyframes pcall{to{fill:#fff}}
#plan .floors{display:grid;grid-template-columns:repeat(auto-fit,minmax(330px,1fr));gap:10px;margin-top:6px}
#plan .fl{margin:0}#plan .fl figcaption{font-size:13px;font-weight:600;margin:0 0 3px}
#plan button.big{font:600 15px system-ui,sans-serif;padding:9px 18px;border:2px solid var(--bad);color:var(--bad);border-radius:8px;user-select:none;touch-action:none}
#plan button.big.sel{background:var(--bad);color:#fff}
body.hasplan:not(.setup) #pmove,body.hasplan:not(.setup) #pload,body.hasplan:not(.setup) #pdel{display:none}
#aed{position:fixed;inset:0;z-index:80;background:var(--bg);display:flex;font:14px system-ui,sans-serif;color:var(--ink)}
#aed .side{width:310px;flex:none;padding:12px 14px;overflow:auto;border-right:1px solid var(--line);background:var(--card);box-sizing:border-box}
#aed h2{font-size:17px;margin:0 0 8px}#aed h3{font-size:13px;margin:12px 0 4px;color:var(--mute);text-transform:uppercase;letter-spacing:.05em}
#aed svg{flex:1;min-width:0;height:100%;cursor:crosshair;touch-action:none;user-select:none}
#aed button{font:14px system-ui,sans-serif;padding:5px 11px;border-radius:6px;border:1px solid var(--line);background:var(--card);color:var(--ink);cursor:pointer;margin:0 4px 4px 0}
#aed button.sel{border-color:var(--call);background:var(--callbg);color:var(--call);font-weight:600}#aed button.go{background:var(--call);border-color:var(--call);color:#fff;font-weight:600}
#aed .list{display:flex;flex-wrap:wrap;gap:3px}#aed .it{padding:3px 7px;border-radius:6px;cursor:pointer;border:1px solid var(--line);font-size:13px}
#aed .it.set{border-color:var(--ok);color:var(--ok);font-weight:600}#aed .it.sel{background:var(--call);border-color:var(--call);color:#fff;font-weight:600}
#aed .keys{font-size:12.5px;color:var(--mute);line-height:1.55;margin-top:6px}#aed .keys b{color:var(--ink)}#aed .now{font-size:13.5px;line-height:1.4;margin:6px 0;min-height:56px}
#aed .wall{fill:none;stroke:var(--mute);stroke-linecap:round}#aed .lbl{fill:var(--mute);font-weight:600;text-anchor:middle;dominant-baseline:middle;pointer-events:none}
#aed .oth{fill:var(--call);fill-opacity:.06;stroke:var(--call);stroke-opacity:.45}#aed .cur{fill:var(--call);fill-opacity:.22;stroke:var(--call)}
#aed .hd{fill:#fff;stroke:var(--call);cursor:grab}#aed .sd{fill:var(--call);stroke:#fff}`;
document.head.appendChild(st);
const box=document.getElementById("plan");if(!box)return;
function load(k,d){try{const v=localStorage.getItem(k);return v?JSON.parse(v):d}catch(e){return d}}
function save(k,v){try{localStorage.setItem(k,JSON.stringify(v));return true}catch(e){return false}}
let plan=load(KP,null),place=load(KU,{}),floor=load(KF,0),units=[],sel=null,msg="",moving=false;
// Highlight areas (Setup): what a device watches, e.g. a hall monitor's stretch of corridor. Drawn faintly, strongly while the
// device calls, talks or is picked; a click inside one picks its device.
let areas=load(KA,{}),drawing=null;
// Devices added or removed by hand in Setup: planned = numbers added before the device is installed (shown grey until it
// is heard); gone = devices taken off the list (the office unit still remembers them until it restarts).
let devs=load(KN,{planned:[],gone:[]});
// Room areas set by hand (Setup): {room:{f,s:[[x,y],..]}} = the spaces filled from these clicked points, each up to its walls;
// or {room:{f,p:[[x,y],..]}} = an outline drawn corner by corner. Either replaces the area worked out from the walls for that room.
let roomAreas=load(KR,{});

// ---- DXF -> floors ---------------------------------------------------------------------------------
function parseDxf(txt){
  const L=txt.split(/\r?\n/),P=[];for(let i=0;i+1<L.length;i+=2)P.push([parseInt(L[i],10),L[i+1].trim()]);
  const blocks={},ents=[];let sec=null,blk=null,hdr=false,cur=null;
  const flush=()=>{if(cur)(blk?blk.ents:ents).push(cur);cur=null};
  for(let i=0;i<P.length;i++){const c=P[i][0],v=P[i][1];
    if(c===0){flush();
      if(v==="SECTION"){sec=(P[i+1]&&P[i+1][0]===2)?P[i+1][1]:null;i++;continue}
      if(v==="ENDSEC"){sec=null;continue}
      if(sec==="BLOCKS"&&v==="BLOCK"){blk={name:"",x:0,y:0,ents:[]};hdr=true;continue}
      if(v==="ENDBLK"){if(blk)blocks[blk.name]=blk;blk=null;hdr=false;continue}
      hdr=false;if(sec==="ENTITIES"||(sec==="BLOCKS"&&blk))cur={t:v,g:[]};continue}
    if(hdr&&blk){if(c===2)blk.name=v;else if(c===10)blk.x=+v;else if(c===20)blk.y=+v;continue}
    if(cur)cur.g.push([c,v]);}
  flush();return{blocks,ents};
}
function g1(e,c,d){for(const p of e.g)if(p[0]===c)return p[1];return d}
function num(e,c,d){const v=g1(e,c,null);return v===null?d:+v}
function cleanText(s){return s.replace(/\\P/g," ").replace(/\\[A-Za-z][^;\\]*;/g,"").replace(/[{}]/g,"").replace(/\s+/g," ").trim()}
function build(dxf){
  const lines={},texts=[],doors={};  // lines[layer] = [[x,y],...] polylines; doors[layer] = [[x,y],...] door middles
  let door=null;  // the points of the door block being drawn
  const add=(lay,pts)=>{if(pts.length>1){(lines[lay]=lines[lay]||[]).push(pts);if(door)for(const q of pts)door.push(q)}};
  function walk(list,xf,over,depth){
    let poly=null;
    for(const e of list){
      let lay=g1(e,8,"0");if(lay==="0"&&over)lay=over;
      const P=(x,y)=>xf(x,y);
      switch(e.t){
      case "LINE":add(lay,[P(num(e,10,0),num(e,20,0)),P(num(e,11,0),num(e,21,0))]);break;
      case "LWPOLYLINE":{const xs=[],ys=[];for(const p of e.g){if(p[0]===10)xs.push(+p[1]);else if(p[0]===20)ys.push(+p[1]);}
        const pts=xs.map((x,k)=>P(x,ys[k]||0));if(num(e,70,0)&1&&pts.length)pts.push(pts[0]);add(lay,pts);break}
      case "POLYLINE":poly={lay,pts:[],closed:num(e,70,0)&1};break;
      case "VERTEX":if(poly)poly.pts.push(P(num(e,10,0),num(e,20,0)));break;
      case "SEQEND":if(poly){if(poly.closed&&poly.pts.length)poly.pts.push(poly.pts[0]);add(poly.lay,poly.pts);poly=null}break;
      case "ARC":case "CIRCLE":{const cx=num(e,10,0),cy=num(e,20,0),r=num(e,40,0);let a0=e.t==="ARC"?num(e,50,0):0,a1=e.t==="ARC"?num(e,51,360):360;
        if(a1<=a0)a1+=360;const n=Math.max(3,Math.ceil((a1-a0)/12)),pts=[];
        for(let k=0;k<=n;k++){const a=(a0+(a1-a0)*k/n)*Math.PI/180;pts.push(P(cx+r*Math.cos(a),cy+r*Math.sin(a)))}add(lay,pts);break}
      case "INSERT":{const b=dxf.blocks[g1(e,2,"")];if(!b||depth>6)break;
        if(!/door/i.test(b.name))break;  // keep it basic: walls and doors only (no cars, sinks, furniture)
        const ix=num(e,10,0),iy=num(e,20,0),sx=num(e,41,1),sy=num(e,42,1),ro=num(e,50,0)*Math.PI/180,co=Math.cos(ro),si=Math.sin(ro);
        const top=!door;if(top)door=[];
        walk(b.ents,(x,y)=>{const u=(x-b.x)*sx,v=(y-b.y)*sy;return xf(ix+u*co-v*si,iy+u*si+v*co)},lay,depth+1);
        if(top){if(door.length){let ax=1e18,bx=-1e18,ay=1e18,by=-1e18;for(const q of door){ax=Math.min(ax,q[0]);bx=Math.max(bx,q[0]);ay=Math.min(ay,q[1]);by=Math.max(by,q[1])}
          (doors[lay]=doors[lay]||[]).push([(ax+bx)/2,(ay+by)/2])}door=null}
        break}
      case "TEXT":case "MTEXT":if(depth===0){let s="";for(const p of e.g)if(p[0]===3)s+=p[1];s+=g1(e,1,"");
        const q=P(num(e,10,0),num(e,20,0));texts.push({lay,s:cleanText(s),x:q[0],y:q[1]})}break;
      }
    }
  }
  walk(dxf.ents,(x,y)=>[x,y],null,0);
  // A floor is a layer with room-number labels (3 digits).
  const byLay={};
  for(const t of texts){const m=t.s.match(/(^|\D)(\d{3})(?!\d)/g);if(!m)continue;
    for(const tok of m){const n=+tok.replace(/\D/g,"");(byLay[t.lay]=byLay[t.lay]||[]).push({n,t})}}
  // The floor number is the most common hundreds digit of its rooms (a floor may also label a room below it).
  const hundOf=lay=>{const c={};for(const r of byLay[lay]){const h=Math.floor(r.n/100);c[h]=(c[h]||0)+1}
    return +Object.keys(c).sort((a,b)=>c[b]-c[a]||a-b)[0]};
  const lays=Object.keys(byLay).filter(l=>lines[l]).sort((a,b)=>hundOf(a)-hundOf(b));
  if(!lays.length)throw new Error("no layer has room-number labels (like \"ART 101\")");
  const floors=[],rooms={};
  lays.forEach((lay,fi)=>{
    const R=v=>Math.round(v*2)/2;let d="";const xs=[],ys=[];
    for(const pl of lines[lay]){d+="M"+pl.map(p=>{xs.push(p[0]);ys.push(-p[1]);return R(p[0])+" "+R(-p[1])}).join("L")}
    const lbl=byLay[lay].map(r=>[R(r.t.x),R(-r.t.y)]);  // room labels: only used to frame the view
    // view: the drawing, but no further than 30% beyond the rooms, so a stray far-off bit doesn't shrink the floor
    const mn=a=>a.reduce((m,v)=>Math.min(m,v),1e18),mx=a=>a.reduce((m,v)=>Math.max(m,v),-1e18);
    const lx=lbl.map(t=>t[0]),ly=lbl.map(t=>t[1]),lw=mx(lx)-mn(lx),lh=mx(ly)-mn(ly);
    const dw=mx(xs)-mn(xs),dh=mx(ys)-mn(ys),few=Math.max(lw,lh)<0.2*Math.max(dw,dh);  // one room or a few close together
    const e=few?1e18:Math.max(0.3*Math.max(lw,lh),0.15*Math.max(dw,dh));  // few: frame the whole drawing
    let x0=Math.max(mn(xs),mn(lx)-e),x1=Math.min(mx(xs),mx(lx)+e),y0=Math.max(mn(ys),mn(ly)-e),y1=Math.min(mx(ys),mx(ly)+e);
    if(x1-x0<1){x0-=1;x1+=1}if(y1-y0<1){y0-=1;y1+=1}
    const hund=hundOf(lay);
    floors.push({name:"Floor "+hund,x0,y0,x1,y1,d,doors:(doors[lay]||[]).map(q=>[R(q[0]),R(-q[1])])});
    for(const r of byLay[lay]){const old=rooms[r.n];  // t: the room's name, the label without its room number ("GYM", "4TH")
      if(!old||Math.floor(r.n/100)===hund)rooms[r.n]={f:fi,x:R(r.t.x),y:R(-r.t.y),t:r.t.s.replace(/(^|\D)\d{3}(?!\d)/g,"$1 ").replace(/[^A-Za-z0-9 .'\/-]/g," ").replace(/\s+/g," ").trim().replace(/^(K|\d+(ST|ND|RD|TH)( ?\/ ?\d+(ST|ND|RD|TH))*|.*(CLASS|SCHOOL).*)$/i,"CLASSROOM").slice(0,24)}}  // any room of pupils ("4TH", "K", "PRE-SCHOOL") is just a classroom: no more is said, and grades move
  });
  return{floors,rooms,when:new Date().toISOString().slice(0,10)};
}

// ---- drawing ----------------------------------------------------------------------------------------
function cls(u){const f=u.flags;if(u.planned)return"plan";if(!u.online)return"bad";if(f&32)return"call";if(u.fault===3||u.fault===4||u.fault===5||(f&16))return"bad";
  if(u.emergency)return"emerg";  // lockdown, evacuate or shelter is on at this unit: red and blinking (a unit that is offline is red and steady)
  if(u.fault||(f&8))return"warn";if(f&1)return"talk";return"ok"}
const rank={bad:4,call:3,emerg:2.5,warn:2,talk:1,ok:0,plan:0};
// The room a unit belongs to on the plan: its own number, or else its group's (the gym's units share the gym).
function home(u){return !plan?0:plan.rooms[u.room]?u.room:u.group&&plan.rooms[u.group]?u.group:0}
function lab(u){const h=home(u);return h&&h!==u.room?h:u.unit}  // the number on a dot: a unit that shares a room (the gym's) shows that room's
function mates(n,all){return units.filter(u=>(all||!place[u.unit])&&home(u)===n).sort((a,b)=>String(a.unit).localeCompare(String(b.unit),undefined,{numeric:true}))}
let spotCache={};
function spotsFor(n,k){  // k places by room n's doors: one = the door nearest the middle of the building; more = doors far apart
  const key=n+":"+k;if(spotCache[key]!==undefined)return spotCache[key];
  const L=plan.rooms[n],all=(doorSpots(L.f)[n]||[]);let out=null;
  if(k===1&&all.length)out=[all[0]];
  else if(k>1&&all.length>=k){const c=centre(L.f,n),d=(a,b)=>Math.hypot(a.x-b.x,a.y-b.y);
    out=[all.reduce((m,q)=>d(q,c)>d(m,c)?q:m)];
    while(out.length<k){let best=null,bd=-1;for(const q of all){if(out.includes(q))continue;const m=Math.min(...out.map(o=>d(o,q)));if(m>bd){bd=m;best=q}}out.push(best)}
    out.sort((a,b)=>a.y-b.y||a.x-b.x)}
  return spotCache[key]=out;
}
function where(u){
  if(place[u.unit])return place[u.unit];const n=home(u);if(!n)return null;
  const ms=mates(n),sp=spotsFor(n,ms.length),i=ms.indexOf(u);
  return sp&&i>=0?{f:plan.rooms[n].f,x:sp[i].x,y:sp[i].y,d:1}:plan.rooms[n];
}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}

// ---- room areas: the walls drawn thick enough to close the door gaps, flood-filled from each room's
// label, then grown back to the walls plus a small margin, so a click on or near a room finds it.
const regCache={};
function regionsFor(fi){
  if(regCache[fi])return regCache[fi];
  const F=plan.floors[fi],W=F.x1-F.x0,H=F.y1-F.y0,M=Math.max(W,H),s=M/700;
  const cw=Math.ceil(W/s)+3,ch=Math.ceil(H/s)+3,N=cw*ch,shut=0.011*M,grow=Math.ceil((shut+0.009*M)/s);
  const cv=document.createElement("canvas");cv.width=cw;cv.height=ch;const c=cv.getContext("2d");
  c.setTransform(1/s,0,0,1/s,-F.x0/s+1,-F.y0/s+1);c.lineWidth=2*shut;c.lineCap="round";c.lineJoin="round";
  c.stroke(new Path2D(F.d));
  const px=c.getImageData(0,0,cw,ch).data,wall=new Uint8Array(N);for(let i=0;i<N;i++)wall[i]=px[i*4+3]>40?1:0;
  const own=new Int16Array(N).fill(-1),list=[];
  for(const n in plan.rooms){const p=plan.rooms[n];if(p.f===fi)list.push({n:+n,x:Math.round((p.x-F.x0)/s+1),y:Math.round((p.y-F.y0)/s+1),k:list.length})}
  const shareOf={};  // region id -> labels in it
  const q=new Int32Array(N);
  for(const L of list){
    let st=-1;  // nearest free pixel to the label (labels can sit on a thick wall)
    for(let r=0;r<8&&st<0;r++)for(let dy=-r;dy<=r&&st<0;dy++)for(let dx=-r;dx<=r;dx++){
      const x=L.x+dx,y=L.y+dy;if(x<0||y<0||x>=cw||y>=ch)continue;const i=y*cw+x;if(!wall[i]){st=i;break}}
    if(st<0)continue;
    if(own[st]>=0){(shareOf[own[st]]=shareOf[own[st]]||[own[st]]).push(L.k);continue}
    let h=0,t=0;q[t++]=st;own[st]=L.k;
    while(h<t){const i=q[h++],x=i%cw;
      for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw])if(j>=0&&j<N&&!wall[j]&&own[j]<0){own[j]=L.k;q[t++]=j}}
    if(t>0.35*N){for(let k=0;k<t;k++)own[q[k]]=-1;L.leak=true}  // ran outside through a gap: use a circle
  }
  for(const id in shareOf){  // several labels in one area: each pixel goes to the nearest label
    const ls=shareOf[id].map(k=>list[k]);
    for(let i=0;i<N;i++)if(own[i]==id){const x=i%cw,y=(i/cw)|0;let b=ls[0],bd=1e18;
      for(const L of ls){const d=(L.x-x)**2+(L.y-y)**2;if(d<bd){bd=d;b=L}}own[i]=b.k}}
  // Unlabelled pockets inside the building (court markings in the gym, closets) that are mostly surrounded by rooms join the
  // nearest labelled room they touch across a wall or line; the outside (touching the edge) stays out.
  {const seen=new Uint8Array(N),pk=new Int32Array(N),D=Math.ceil(2*shut/s)+3,dd=new Uint16Array(N);
   const out=new Uint8Array(N);  // the outdoors: free pixels reached from the picture's edge
   {let h=0,t=0;for(let i=0;i<N;i++){const x=i%cw,y=(i/cw)|0;if((x===0||y===0||x===cw-1||y===ch-1)&&!wall[i]&&own[i]<0){out[i]=1;q[t++]=i}}
    while(h<t){const i=q[h++],x=i%cw;for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw])if(j>=0&&j<N&&!wall[j]&&own[j]<0&&!out[j]){out[j]=1;q[t++]=j}}}
   for(let pass=0,changed=true;pass<6&&changed;pass++){changed=false;seen.fill(0);
   for(let i0=0;i0<N;i0++){if(wall[i0]||own[i0]>=0||seen[i0])continue;
     let n=0,edge=false,sx=0,sy=0;pk[n++]=i0;seen[i0]=1;
     for(let h=0;h<n;h++){const i=pk[h],x=i%cw,y=(i/cw)|0;sx+=x;sy+=y;if(x===0||y===0||x===cw-1||y===ch-1)edge=true;
       for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw])if(j>=0&&j<N&&!wall[j]&&own[j]<0&&!seen[j]){seen[j]=1;pk[n++]=j}}
     if(edge||n>0.35*N)continue;
     const touch=new Set(),fr=[],mark=new Set();let ownN=0,openN=0;  // walk out through the walls / lines, up to D pixels
     for(let k=0;k<n;k++){fr.push(pk[k]);dd[pk[k]]=0;mark.add(pk[k])}
     for(let h=0;h<fr.length;h++){const i=fr[h],x=i%cw;if(dd[i]>=D)continue;
       for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw]){if(j<0||j>=N||mark.has(j))continue;mark.add(j);
         if(own[j]>=0){touch.add(own[j]);ownN++;continue}if(wall[j]){dd[j]=dd[i]+1;fr.push(j)}else if(out[j])openN++}}
     if(!touch.size||openN>ownN)continue;  // it borders more outdoors than rooms (a stairwell in a corner of the building): not part of a room
     const cx=sx/n,cy=sy/n;let best=-1,bd=1e18;
     for(const k of touch){const L=list[k],d=(L.x-cx)**2+(L.y-cy)**2;if(d<bd){bd=d;best=k}}
     for(let k=0;k<n;k++)own[pk[k]]=best;changed=true}}}
  // grow every area into the walls and a little beyond (the walls' own thickness plus a click margin)
  let h=0,t=0;for(let i=0;i<N;i++)if(own[i]>=0)q[t++]=i;
  const dist=new Uint16Array(N);
  while(h<t){const i=q[h++],x=i%cw;if(dist[i]>=grow)continue;
    for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw])if(j>=0&&j<N&&own[j]<0){own[j]=own[i];dist[j]=dist[i]+1;q[t++]=j}}
  for(const L of list)if(L.leak){const R=Math.round(0.03*M/s);
    for(let dy=-R;dy<=R;dy++)for(let dx=-R;dx<=R;dx++){const x=L.x+dx,y=L.y+dy;
      if(x>=0&&y>=0&&x<cw&&y<ch&&dx*dx+dy*dy<=R*R&&own[y*cw+x]<0)own[y*cw+x]=L.k}}
  for(const L of list){const A=roomAreas[L.n];if(!A||A.f!==fi||!A.s||!A.s.length)continue;  // filled by hand: the clicked spaces, each up to its walls
    for(let i=0;i<N;i++)if(own[i]===L.k)own[i]=-1;
    const zone=new Uint8Array(N),zd=new Uint16Array(N);let h=0,t=0;
    for(const sd of A.s){const sx=Math.round((sd[0]-F.x0)/s+1),sy=Math.round((sd[1]-F.y0)/s+1);let st=-1;
      for(let r=0;r<10&&st<0;r++)for(let dy=-r;dy<=r&&st<0;dy++)for(let dx=-r;dx<=r;dx++){
        const x=sx+dx,y=sy+dy;if(x<0||y<0||x>=cw||y>=ch)continue;const i=y*cw+x;if(!wall[i]){st=i;break}}
      if(st<0||zone[st])continue;
      const t0=t;let edge=false;q[t++]=st;zone[st]=1;
      for(let hh=t0;hh<t;hh++){const i=q[hh],x=i%cw,y=(i/cw)|0;if(x===0||y===0||x===cw-1||y===ch-1)edge=true;
        for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw])if(j>=0&&j<N&&!wall[j]&&!zone[j]){zone[j]=1;q[t++]=j}}
      if(edge){for(let k=t0;k<t;k++)zone[q[k]]=0;t=t0;A.out=true}}  // it ran outdoors through a gap (it reached the edge of the picture): not a room. A big room, a gym, is fine.
    while(h<t){const i=q[h++],x=i%cw;if(zd[i]>=grow)continue;  // out into the walls round it, as for every room
      for(const j of [x>0?i-1:-1,x<cw-1?i+1:-1,i-cw,i+cw])if(j>=0&&j<N&&wall[j]&&!zone[j]){zone[j]=1;zd[j]=zd[i]+1;q[t++]=j}}
    for(let i=0;i<N;i++)if(zone[i])own[i]=L.k}
  for(const L of list){const A=roomAreas[L.n];if(!A||A.f!==fi||!A.p||A.p.length<3)continue;  // drawn by hand: only what is inside the outline
    for(let i=0;i<N;i++)if(own[i]===L.k)own[i]=-1;
    c.setTransform(1,0,0,1,0,0);c.clearRect(0,0,cw,ch);c.setTransform(1/s,0,0,1/s,-F.x0/s+1,-F.y0/s+1);
    c.beginPath();A.p.forEach((q,j)=>j?c.lineTo(q[0],q[1]):c.moveTo(q[0],q[1]));c.closePath();c.fill();
    const d=c.getImageData(0,0,cw,ch).data;for(let i=0;i<N;i++)if(d[i*4+3]>127)own[i]=L.k}
  return regCache[fi]={s,cw,ch,own,list,F,img:{}};
}
function roomAt(fi,x,y){const g=regionsFor(fi),i=Math.round((y-g.F.y0)/g.s+1)*g.cw+Math.round((x-g.F.x0)/g.s+1);
  const k=g.own[i];return k>=0&&k!==undefined?g.list[k].n:0}
// For every door of a floor: the rooms it opens into, and a spot just inside each (a step in from the door).
function doorSpots(fi){
  const g=regionsFor(fi);if(g.spots)return g.spots;const F=g.F,M=fsz(F),sp={},cx=(F.x0+F.x1)/2,cy=(F.y0+F.y1)/2;
  for(const d of F.doors||[]){const by={};
    for(const rr of [0.03,0.045])for(let a=0;a<16;a++){const dx=Math.cos(a*Math.PI/8),dy=Math.sin(a*Math.PI/8),n=roomAt(fi,d[0]+dx*rr*M,d[1]+dy*rr*M);
      if(!n)continue;const b=by[n]=by[n]||{x:0,y:0,c:0};b.x+=dx;b.y+=dy;b.c++}
    let top=0,second=0;for(const n in by){const c=by[n].c;if(c>top){second=top;top=c}else if(c>second)second=c}  // a door joins two spaces: only the rooms it clearly opens into
    for(const n in by){const b=by[n],l=Math.hypot(b.x,b.y);if(b.c<3||b.c<0.6*top||b.c<second||l<0.3*b.c)continue;
      const x=d[0]+b.x/l*0.035*M,y=d[1]+b.y/l*0.035*M;if(roomAt(fi,x,y)!==+n)continue;
      (sp[n]=sp[n]||[]).push({x:Math.round(x),y:Math.round(y),c:Math.hypot(x-cx,y-cy),k:b.c,dx:d[0],dy:d[1]})}}
  for(const n in sp)sp[n].sort((a,b)=>a.c-b.c);
  return g.spots=sp;
}
function centre(fi,n){  // the middle of a room's area
  const g=regionsFor(fi);g.cen=g.cen||{};if(g.cen[n])return g.cen[n];const L=g.list.find(l=>l.n===n);let sx=0,sy=0,c=0;
  if(L)for(let i=0;i<g.own.length;i++)if(g.own[i]===L.k){sx+=i%g.cw;sy+=(i/g.cw)|0;c++}
  return g.cen[n]=c?{x:(sx/c-1)*g.s+g.F.x0,y:(sy/c-1)*g.s+g.F.y0}:{x:plan.rooms[n].x,y:plan.rooms[n].y};
}
function highlight(fi,n){  // the room's area as a translucent image over the plan
  const g=regionsFor(fi);if(g.img[n])return g.img[n];const L=g.list.find(l=>l.n===n);if(!L)return"";
  const cv=document.createElement("canvas");cv.width=g.cw;cv.height=g.ch;const c=cv.getContext("2d"),im=c.createImageData(g.cw,g.ch);
  for(let i=0;i<g.own.length;i++)if(g.own[i]===L.k){im.data[i*4]=29;im.data[i*4+1]=78;im.data[i*4+2]=216;im.data[i*4+3]=70}
  c.putImageData(im,0,0);return g.img[n]=cv.toDataURL();
}
function unitsIn(fi,n){return units.filter(u=>{const p=where(u);return p&&p.f===fi&&(u.room===n||roomAt(fi,p.x,p.y)===n)})}

let hot=0,hotF=0,hotUs=[],actHtml=null;
const fsz=F=>Math.max(F.x1-F.x0,F.y1-F.y0);  // room shown highlighted (picked, talking or ringing), its floor; the action row shown
// Every floor is drawn at the same scale, in a pane that shows the rooms and devices: the largest floor's rooms just fit.
// What lies further out in the drawing (an outbuilding) is still there: scroll the pane to it.
let view=null;  // {w,h: the frame every pane shows, in plan units; c:[{x,y}] its middle on each floor}
function frames(){const b=plan.floors.map((F,fi)=>{const g=regionsFor(fi);let x0=1e18,x1=-1e18,y0=1e18,y1=-1e18;const add=(x,y)=>{x0=Math.min(x0,x);x1=Math.max(x1,x);y0=Math.min(y0,y);y1=Math.max(y1,y)};
    for(let i=0;i<g.own.length;i++)if(g.own[i]>=0){const x=(i%g.cw-1)*g.s+F.x0,y=(((i/g.cw)|0)-1)*g.s+F.y0;add(x,y)}
    for(const k in place)if(place[k].f===fi)add(place[k].x,place[k].y);
    for(const k in areas)if(areas[k].f===fi)for(const q of areas[k].p)add(q[0],q[1]);
    return x1<x0?{x0:F.x0,x1:F.x1,y0:F.y0,y1:F.y1}:{x0,x1,y0,y1}});
  const m=1.1;view={w:m*Math.max(...b.map(q=>q.x1-q.x0)),h:m*Math.max(...b.map(q=>q.y1-q.y0)),c:b.map(q=>({x:q.x0,y:q.y0}))}}  // c: the top left corner of each floor's rooms
const vsz=()=>Math.max(view.w,view.h);  // dots, lines and text are sized by the shared frame, so they match on every floor
let laySig="";
function layout(force){if(!plan||!view)return;const P=plan.floors.map((F,i)=>document.getElementById("pv"+i));if(P.some(p=>!p||!p.clientWidth||!p.clientHeight))return;
  const sig=P.map(p=>p.clientWidth+"x"+p.clientHeight).join();if(!force&&sig===laySig)return;laySig=sig;
  const k=Math.min(...P.map(p=>Math.min(p.clientWidth/view.w,p.clientHeight/view.h)));  // pixels per plan unit: the tightest pane sets it for every floor
  plan.floors.forEach((F,i)=>{const pv=P[i],svg=document.getElementById("psvg"+i),pw=pv.clientWidth,ph=pv.clientHeight,fw=pw/k,fh=ph/k;  // what this pane shows
    const fx=view.c[i].x-vsz()*0.045,fy=view.c[i].y-vsz()*0.02,m=vsz()*0.02,X0=Math.min(fx,F.x0-m),Y0=Math.min(fy,F.y0-m),X1=Math.max(fx+fw,F.x1+m),Y1=Math.max(fy+fh,F.y1+m);
    svg.setAttribute("viewBox",X0+" "+Y0+" "+(X1-X0)+" "+(Y1-Y0));svg.style.width=(X1-X0)/fw*pw+"px";svg.style.height=(Y1-Y0)/fh*ph+"px";
    pv.scrollLeft=(fx-X0)/fw*pw;pv.scrollTop=(fy-Y0)/fh*ph;pv._hx=pv.scrollLeft;pv._hy=pv.scrollTop})}
let layT=0;window.addEventListener("resize",()=>{clearTimeout(layT);layT=setTimeout(()=>layout(true),150)});
function full(){
  actHtml=null;document.body.classList.toggle("hasplan",!!plan);
  if(!plan){box.innerHTML=`<div class="bar"><b>Floor plan</b><button id="pload">Load a DXF floor plan…</button><button id="pdemo">Show a demo plan</button>
    <span class="hint">Shows every unit on its room. The file stays in this browser only: it is not sent to the unit.</span>${msg?`<span class="hint">${esc(msg)}</span>`:""}</div>`;
    hook();return}
  box.innerHTML=`<div class="pside"><div class="bar"><b>Plan tools</b><button id="pscale" title="Needed to show people where they stand">Plan scale</button><button id="pmove">Move dots</button><button id="pload">Load another DXF…</button><button id="pdel">Remove</button></div>
    <div id="phint"></div></div><div class="floors">`+(frames(),plan.floors).map((F,i)=>{const w=F.x1-F.x0,h=F.y1-F.y0,m=vsz()*0.02,g=regionsFor(i);
      return `<figure class="fl"><figcaption id="pcap${i}"></figcaption><div class="pv" id="pv${i}" style="aspect-ratio:${view.w}/${view.h}">
      <svg id="psvg${i}" data-f="${i}" viewBox="${F.x0-m} ${F.y0-m} ${w+2*m} ${h+2*m}" preserveAspectRatio="xMidYMid meet" style="touch-action:none;width:100%">
      <image id="phl${i}" x="${F.x0-g.s}" y="${F.y0-g.s}" width="${g.cw*g.s}" height="${g.ch*g.s}" preserveAspectRatio="none"/>
      <path class="wall" d="${F.d}" stroke-width="${vsz()*0.002}"/><g id="pdots${i}"></g></svg></div></figure>`}).join("")+`</div>`;
  hook();part();layout(true);requestAnimationFrame(()=>layout(true));
}
function holdButton(el,on,off){  // a button that acts while it is held
  if(!el)return;let held=false;
  el.addEventListener("pointerdown",ev=>{ev.preventDefault();try{el.setPointerCapture(ev.pointerId)}catch(e){}held=true;el.classList.add("sel");on()});
  for(const e of ["pointerup","pointercancel","lostpointercapture"])el.addEventListener(e,()=>{if(!held)return;held=false;el.classList.remove("sel");off()});
}
// Under a unit's number: what its people sensor reports (u.ppl[0]: 0-3, 3 = three or more; u.radar[0]: 1 = presence only).
// It goes below the dot, or where Setup put it for this unit (place[unit].t: "a" above, "l" left, "r" right), so that
// the texts of units that sit close together do not cover each other.
// Three or more (the most a sensor follows): a dark badge with a small group of people and "3+" instead, and no dots for
// that unit: the sensor only reports the three nearest, so dots would show three where there may be a whole class.
function pplTag(u,x,y,r,pos){if(!u.online||!u.ppl||!u.radar)return"";const n=u.ppl[0],k=u.radar[0];
  // a small badge, a person icon and the count ("0", "1", "2", "3+"; "1+" for a sensor that only says someone is there),
  // in the middle of the unit's view wedge, or beside the dot when the unit has no direction
  const t=k===2?(n>=3?"3+":String(n)):(n?"1+":"0"),w=r*(1.95+0.58*t.length),h=r*1.4,p=where(u),f=p?facing(u,p,p.f):null;
  let bx,by;if(f){const d=r*(2.4+0.7*Math.abs(f.dx));bx=x+f.dx*d-w/2;by=y+f.dy*d-h/2}
  else{bx=pos==="l"?x-r*1.35-w:pos==="r"?x+r*1.35:x-w/2;by=pos==="a"?y-r*1.3-h:pos==="l"||pos==="r"?y-h/2:y+r*1.2}
  const P=(cx,cy,q)=>`<circle cx="${bx+cx*r}" cy="${by+cy*r}" r="${q*r}"/><path d="M${bx+(cx-q*1.65)*r} ${by+1.22*r}a${q*1.65*r} ${q*1.65*r} 0 0 1 ${q*3.3*r} 0z"/>`;
  const tip=k===2?(n>=3?"3 or more people detected":n===1?"1 person detected":n+" people detected"):(n?"Someone detected":"No one detected");
  return `<g style="pointer-events:none"${n?"":' opacity=".5"'}><title>${tip}</title><rect x="${bx}" y="${by}" width="${w}" height="${h}" rx="${h/2}" fill="var(--ink)" stroke="var(--bg)" stroke-width="${r*0.14}"/><g fill="var(--bg)" opacity=".75">${P(1.2,0.42,0.2)}</g><g fill="var(--bg)">${P(0.66,0.5,0.24)}</g><text x="${bx+r*1.72}" y="${by+r*1.07}" font-size="${r*1.05}" font-weight="700" fill="var(--bg)">${t}</text></g>`}
// Which way a unit faces (its speaker, camera and people sensor): the direction set by hand in Setup (place[unit].a, degrees,
// 0 = to the right on the plan, 90 = down), or else from its dot towards the middle of its room. n, c: its room and that room's
// middle (none for a hall monitor turned by hand: it has no room to keep its people in).
function facing(u,p,fi){const own=home(u),set=typeof p.a==="number",n=own||(set?0:roomAt(fi,p.x,p.y)),c=n?centre(fi,n):null;
  if(set){const t=p.a*Math.PI/180;return{dx:Math.cos(t),dy:Math.sin(t),n,c}}
  if(!c)return null;const dx=c.x-p.x,dy=c.y-p.y,l=Math.hypot(dx,dy);return l<1e-6?null:{dx:dx/l,dy:dy/l,n,c}}
// The view wedge under a unit's dot: 60 degrees either side of where it faces, inside its room. Faint for every unit, stronger for the picked
// unit or room, as far as the people sensor reaches (about 6 m) when the plan's scale is set.
function fan(u,p,fi,x,y,r){const f=facing(u,p,fi);if(!f)return"";
  const big=sel===String(u.unit)||hotUs.includes(u)||(hot&&!hotUs.length&&hot===home(u)),len=plan.upm?6*plan.upm:r*(big?5:3);  // with the scale set: as far as the sensor reaches, 6 m (20 ft)
  // cut off at the room's walls (a unit with a room): each ray stops where it leaves the room's area
  const t=Math.atan2(f.dy,f.dx),h=Math.PI/3,g=regionsFor(fi),A=areas[u.unit],crop=A&&A.f===fi&&A.p&&A.p.length>2?A.p:null,  // an outline drawn for the device in Setup crops its wedge
    key=[u.unit,x,y,Math.round(t*100),Math.round(len),f.n,crop?JSON.stringify(crop):""].join("|");g.fans=g.fans||{};
  if(!g.fans[key]){const N=big?24:12,pts=[];
    for(let i=0;i<=N;i++){const a=t-h+2*h*i/N,ca=Math.cos(a),sa=Math.sin(a);let d=len;
      if(crop){let inside=false;d=0;for(let q=0;q<=len;q+=g.s){if(inP(crop,x+q*ca,y+q*sa)){inside=true;d=q}else if(inside)break}}
      else if(f.n){let inside=false;for(let q=0;q<=len;q+=g.s){if(roomAt(fi,x+q*ca,y+q*sa)===f.n)inside=true;else if(inside){d=q-g.s;break}}}
      pts.push((x+d*ca).toFixed(1)+" "+(y+d*sa).toFixed(1))}
    g.fans[key]=pts.join("L")}
  return `<path d="M${x} ${y}L${g.fans[key]}Z" fill="var(--call)" fill-opacity="${big?0.2:0.13}" stroke="var(--call)" stroke-opacity="${big?0.8:0.45}" stroke-width="${r*0.08}"${big?` stroke-dasharray="${r*0.5} ${r*0.4}"`:""} style="pointer-events:none"/>`}
// A floor's head count for its caption, from the people sensors on it (a room with several units counts once). A sensor
// that only says "three or more" or "someone" makes it "more than N"; otherwise the count is exact.
function pplFloor(fi){const by={};let any=false,open=false;
  for(const u of units){const p=where(u);if(!p||p.f!==fi||!u.online||!u.ppl||!u.radar)continue;any=true;
    const k=home(u)||"u"+u.unit,n=u.radar[0]===2?u.ppl[0]:(u.ppl[0]?1:0);if(n&&(u.radar[0]!==2||n>=3))open=true;by[k]=Math.max(by[k]||0,n)}
  if(!any)return"";let t=0;for(const k in by)t+=by[k];
  return " - "+(open?(t>1?"more than "+(t-1)+(t===2?" person":" people"):"people present"):t?t+(t===1?" person present":" people present"):"no people present")}
// The little window by a picked room ("Call room N? Place call / Cancel"): nothing is sent until a button in it is pressed; it opens beside the click, so a second click on the same spot does nothing.
let popAt=null;
function pactEl(){let e=document.getElementById("pact");if(!e){e=document.createElement("div");e.id="pact";document.body.appendChild(e)}return e}
function unpick(){hot=0;hotUs=[];part();if(window.onPlanUnpick)window.onPlanUnpick()}
const inP=(P,x,y)=>{let c=false;for(let i=0,j=P.length-1;i<P.length;j=i++){const a=P[i],b=P[j];if((a[1]>y)!==(b[1]>y)&&x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0])c=!c}return c};
function part(){  // what changes every refresh: captions, hint, dots, highlight (the drawings themselves stay)
  if(!plan||!document.getElementById("psvg0"))return full();
  const fc=plan.floors.map(()=>({n:0,worst:"ok"}));const un=[];
  for(const u of units){const p=where(u);if(!p){un.push(u);continue}const c=fc[p.f];if(!c)continue;c.n++;if(rank[cls(u)]>rank[c.worst])c.worst=cls(u)}
  layout();
  plan.floors.forEach((F,fi)=>{const r=vsz()*0.018;
    document.getElementById("pcap"+fi).innerHTML=`${esc(F.name)}${pplFloor(fi)}${fc[fi].worst!=="ok"?` <span style="color:var(--${fc[fi].worst==="talk"?"talk":fc[fi].worst})">●</span>`:""}`;
    const spots={};for(const u of units){const p=where(u);if(!p||p.f!==fi)continue;const k=p.x+","+p.y;(spots[k]=spots[k]||[]).push(u)}
    let dots="";
    for(const k in areas){const A=areas[k];if(A.f!==fi)continue;const u=units.find(x=>String(x.unit)===k),c=u?cls(u):"";
      const on=u&&(c==="call"||c==="talk"||hotUs.includes(u)||(u.online&&u.emergency));
      dots+=`<polygon class="area${on?" on":""}" data-a="${esc(k)}" points="${A.p.map(q=>q.join(",")).join(" ")}" stroke-width="${r*0.2}" stroke-dasharray="${r*0.9} ${r*0.7}"><title>Area of ${esc(k)}</title></polygon>`}
    if(drawing&&drawing.f===fi)dots+=(drawing.flood?"":`<polyline points="${drawing.p.map(q=>q.join(",")).join(" ")}" fill="none" stroke="var(--call)" stroke-width="${r*0.3}"/>`)+
      drawing.p.map(q=>`<circle cx="${q[0]}" cy="${q[1]}" r="${r*0.45}" fill="var(--call)"/>`).join("");
    // no dots while an area is being set: they would be in the way
    let fans="",ud="";  // the view wedges go under all the dots
    if(!drawing)for(const k in spots){const us=spots[k],p=where(us[0]);us.forEach((u,i)=>{const x=p.x+(i-(us.length-1)/2)*r*2.3,y=p.y+(p.d?0:fsz(F)*0.011*1.6);
      fans+=fan(u,where(u),fi,x,y,r);
      const mark=sel===String(u.unit)?` style="stroke:var(--call);stroke-width:${r*0.45}"`:"";  // a unit that is not a room of the plan (a hall monitor) is drawn square
      ud+=`<g data-u="${u.unit}">`+(home(u)?`<circle class="dot ${cls(u)}" cx="${x}" cy="${y}" r="${r}" stroke-width="${r*0.18}"${mark}><title>${esc(u.unit)}</title></circle>`:
        `<rect class="dot ${cls(u)}" x="${x-r}" y="${y-r}" width="${2*r}" height="${2*r}" rx="${r*0.3}" stroke-width="${r*0.18}"${mark}><title>${esc(u.unit)} (not a room)</title></rect>`)+
        `<text class="num" x="${x}" y="${y+r*0.36}" font-size="${r*0.95}" text-anchor="middle">${esc(lab(u))}</text>`+pplTag(u,x,y,r,where(u).t)+`</g>`})}
    dots+=fans+ud;
    // people seen by a unit's mmWave sensor: small black dots. The sensor looks the way the unit faces (facing());
    // with the plan's scale set they are put where they stand, without it they line up in the middle of the room.
    if(!drawing)for(const u of units){const R=u.radar;if(!R||R.length<3||!u.online)continue;if(R[0]===2&&u.ppl&&u.ppl[0]>=3)continue;  // three or more: the "3+" badge says it, no dots
      const p=where(u);if(!p||p.f!==fi)continue;
      const fc=facing(u,p,fi);if(!fc)continue;const n=fc.n,c=fc.c,dx=fc.dx,dy=fc.dy;
      const k=(R.length-1)/2,S=plan.upm?plan.upm/1000:0;if(!S&&!c)continue;
      for(let i=0;i<k;i++){let x,y;
        if(S){x=p.x+dx*R[2+2*i]*S-dy*R[1+2*i]*S;y=p.y+dy*R[2+2*i]*S+dx*R[1+2*i]*S;
          if(c)for(let t=0;t<5&&roomAt(fi,x,y)!==n;t++){x=(x+c.x)/2;y=(y+c.y)/2}}
        else{x=c.x+(i-(k-1)/2)*r*1.5;y=c.y+r*2.2}
        dots+=`<circle class="ppl" cx="${x}" cy="${y}" r="${r*0.5}" stroke-width="${r*0.14}"><title>Someone seen by the sensor of ${esc(u.unit)}</title></circle>`}}
    for(const n in plan.rooms){if(plan.rooms[n].f!==fi||mates(+n,true).length<2)continue;  // dots placed by hand count too
      const c=centre(fi,+n),t="Call entire "+((window.planGroupName&&window.planGroupName(+n))||(plan.rooms[n].t||"room "+n).toLowerCase()),w=r*(t.length*0.95+2.5),h=r*3.2;
      let st="ok";for(const u of mates(+n,true)){const q=cls(u);if(rank[q]>rank[st]||(q==="plan"&&st==="ok"))st=q}  // the button has the colour of the room's worst unit: green when all are ready
      dots+=`<g data-all="${n}" style="cursor:pointer"><rect class="${st}" x="${c.x-w/2}" y="${c.y-h/2}" width="${w}" height="${h}" rx="${r*0.8}" stroke="var(--card)" stroke-width="${r*0.22}"/>`+
        `<text x="${c.x}" y="${c.y+r*0.55}" font-size="${r*1.55}" font-weight="700" fill="#fff" text-anchor="middle" style="pointer-events:none">${esc(t)}</text></g>`}
    document.getElementById("pdots"+fi).innerHTML=dots;
    const hl=document.getElementById("phl"+fi),href=hot&&hotF===fi?highlight(fi,hot):"";if(hl.getAttribute("href")!==href)hl.setAttribute("href",href)});
  // the picked room's own buttons (drawn only when they change, so a held button is never replaced)
  const who=hotUs.length>1?"all of "+esc((plan.rooms[hot]&&plan.rooms[hot].t||"room "+hot).toLowerCase())+" ("+hotUs.length+" intercoms)":hotUs.length?"intercom "+esc(lab(hotUs[0])):"room "+hot;
  const a=hot&&window.onPlanHold&&!sel&&!moving?`<b>Call ${who}?</b><button id="pring" class="big">Place call</button><button id="ptalk">Hold to talk</button><button id="pclose">Cancel</button>`:"";
  if(a!==actHtml){actHtml=a;const e=pactEl();e.innerHTML=a;const n=hot,f=hotF,us=hotUs,inf=()=>({room:n,units:us.length?us:unitsIn(f,n),one:us.length===1});
    holdButton(document.getElementById("ptalk"),()=>window.onPlanHold(inf()),()=>{if(window.onPlanHoldEnd)window.onPlanHoldEnd(inf())});
    const pr=document.getElementById("pring");if(pr)pr.onclick=()=>{if(window.onPlanRing)window.onPlanRing(inf())};const pc=document.getElementById("pclose");if(pc)pc.onclick=unpick}
  {const e=pactEl();e.style.display=a?"flex":"none";if(a){let q=popAt;
      if(!q){  // the page picked the room itself (it is calling the office): beside its "Call entire" button or its first dot
        const us=hotUs.length?hotUs:unitsIn(hotF,hot);let el=document.querySelector('#plan g[data-all="'+hot+'"]');
        for(const u of us){if(el)break;el=[...document.querySelectorAll("#plan g[data-u]")].find(g=>g.dataset.u===String(u.unit))}
        if(el){const b=(el.querySelector(".dot")||el).getBoundingClientRect();q={x:b.right-18,y:b.bottom-18}}else q={x:innerWidth*0.25,y:innerHeight*0.25}}
    e.style.left=Math.max(4,Math.min(q.x+18,innerWidth-e.offsetWidth-8))+"px";e.style.top=Math.max(4,Math.min(q.y+18,innerHeight-e.offsetHeight-8))+"px"}}
  const chips=un.map(u=>`<button class="chip ${sel===String(u.unit)?"sel":""}" data-u="${u.unit}">${esc(u.unit)}</button>`).join("");
  const act=window.onPlanHold?"Click an intercom's dot or its room, then press Place call in the little window beside it, or Cancel.":"Click a room to pick it.";
  document.getElementById("phint").innerHTML=
    drawing&&drawing.flood?`<div class="hint"><b>Room areas.</b> Room <select id="paroom">${Object.keys(plan.rooms).map(Number).sort((a,b)=>a-b).map(n=>`<option value="${n}"${n===drawing.room?" selected":""}>${n}${roomAreas[n]?" ✓":""}</option>`).join("")}</select>
 (on ${esc(plan.floors[drawing.f].name)}, shown in blue). <b>Click inside the room on the plan:</b> the space fills up to its walls and is saved at once. Click more spaces to add them. ${drawing.p.length} filled.${roomAreas[drawing.room]&&roomAreas[drawing.room].out?" <b>The last click was not inside closed walls (the fill ran outdoors), so nothing was filled there: press Undo last, then Draw corners instead.</b>":""}
 <button id="paundo">Undo last</button> <button id="paauto">Back to automatic</button> <button id="pacor">Draw corners instead</button> <button id="pafin">Done</button></div>`:
    drawing?`<div class="hint"><b>Area of ${drawing.room?"room ":""}${esc(drawing.u)}:</b> click its corners on the plan, one after another (${drawing.p.length} so far). <button id="pafin">Finish</button> <button id="pacan">Cancel</button></div>`:
    sel?`<div class="hint"><b>Unit ${esc(sel)}:</b> click the map where it is, or turn it to face the way its speaker and camera point. Its text: <button id="ptb">below</button> <button id="pta">above</button> <button id="ptl">left</button> <button id="ptr">right</button> &nbsp; <button id="pturnl">Turn left</button> <button id="pturnr">Turn right</button>${place[sel]&&typeof place[sel].a==="number"?` <button id="pface">Face the middle of its room</button>`:""} <button id="pcancel">Done</button>${place[sel]?` <button id="preset">Back to its room</button>`:""}</div>`:
    moving?`<div class="hint">Click a dot, then click where it goes.</div>`:
    un.length?`<div class="hint">${act} Not on the plan yet: ${chips} pick one, then click the map.</div>`:`<div class="hint">${act}</div>`;
  const mv=document.getElementById("pmove");mv.textContent=moving?"Done moving":"Move dots";mv.className=moving?"sel":"";
  if(msg)document.getElementById("phint").innerHTML+=`<div class="hint">${esc(msg)}</div>`;
  const b=id=>document.getElementById(id);
  if(b("pcancel"))b("pcancel").onclick=()=>{sel=null;part()};
  const turn=d=>{const u=units.find(x=>String(x.unit)===sel),p=u&&where(u);if(!p)return;const f=facing(u,p,p.f);
    const a0=typeof p.a==="number"?p.a:f?Math.atan2(f.dy,f.dx)*180/Math.PI:0;
    place[sel]=Object.assign({},p,{a:((Math.round((a0+d)/15)*15)%360+360)%360});save(KU,place);spotCache={};part();if(window.onPlanSetup)window.onPlanSetup()};
  if(b("pturnl"))b("pturnl").onclick=()=>turn(-15);
  if(b("pturnr"))b("pturnr").onclick=()=>turn(15);
  const textAt=k=>{const u=units.find(x=>String(x.unit)===sel),p=u&&where(u);if(!p)return;const q=Object.assign({},p);if(k)q.t=k;else delete q.t;
    place[sel]=q;save(KU,place);spotCache={};part();if(window.onPlanSetup)window.onPlanSetup()};
  for(const [id,k] of [["ptb",""],["pta","a"],["ptl","l"],["ptr","r"]])if(b(id))b(id).onclick=()=>textAt(k);
  if(b("pface"))b("pface").onclick=()=>{delete place[sel].a;save(KU,place);part();if(window.onPlanSetup)window.onPlanSetup()};
  const fresh=()=>{for(const k in regCache)delete regCache[k];spotCache={}};
  const floodSet=()=>{const d=drawing;if(d.p.length)roomAreas[d.room]={f:d.f,s:d.p.slice()};else delete roomAreas[d.room];fresh();save(KR,roomAreas)};
  if(b("paroom"))b("paroom").onchange=()=>startRoom(+b("paroom").value);
  if(b("paauto"))b("paauto").onclick=()=>{drawing.p=[];floodSet();part()};
  if(b("paundo"))b("paundo").onclick=()=>{drawing.p.pop();floodSet();part()};
  if(b("pacor"))b("pacor").onclick=()=>{drawing.p=[];drawing.flood=false;part()};
  if(b("pacan"))b("pacan").onclick=()=>{if(drawing.room)hot=0;drawing=null;part()};
  if(b("pafin"))b("pafin").onclick=()=>{const room=drawing.room;
    if(drawing.flood){drawing=null;hot=room;hotUs=[];hotF=plan.rooms[room].f;part();if(window.onPlanSetup)window.onPlanSetup();return}
    if(drawing.p.length>2){if(room){roomAreas[room]={f:drawing.f,p:drawing.p};save(KR,roomAreas);for(const k in regCache)delete regCache[k];spotCache={}}
      else{areas[drawing.u]={f:drawing.f,p:drawing.p};save(KA,areas)}}
    drawing=null;if(room){hot=room;hotUs=[];hotF=plan.rooms[room].f}part();if(window.onPlanSetup)window.onPlanSetup()};
  if(b("preset"))b("preset").onclick=()=>{delete place[sel];save(KU,place);spotCache={};sel=null;part()};
  box.querySelectorAll("button.chip").forEach(t=>t.onclick=()=>{sel=t.dataset.u;part()});
}
function hook(){
  const fi=document.getElementById("pfile")||Object.assign(document.createElement("input"),{type:"file",accept:".dxf",id:"pfile",hidden:true});
  if(!fi.parentNode){document.body.appendChild(fi);fi.addEventListener("change",()=>{const f=fi.files[0];if(!f)return;
    const rd=new FileReader();rd.onload=()=>loadText(rd.result);rd.readAsText(f);fi.value=""})}
  const b=id=>document.getElementById(id);
  if(b("pload"))b("pload").onclick=()=>fi.click();
  if(b("pdemo"))b("pdemo").onclick=showDemo;
  if(b("pmove"))b("pmove").onclick=()=>{moving=!moving;sel=null;part()};
  if(b("pscale"))b("pscale").onclick=()=>{const F=plan.floors[0],W=F.x1-F.x0,now=plan.upm?(W/plan.upm).toFixed(1):"";
    const t=prompt("To show people where they stand, the plan needs its scale. How long is the drawing of "+F.name+" from its left edge to its right edge, in metres? (1 m = 3.28 ft)",now);
    if(t===null)return;const m=parseFloat(t);if(m>0){plan.upm=W/m}else{delete plan.upm}save(KP,plan);part()};
  if(b("parea"))b("parea").onclick=()=>{if(drawing){drawing=null;part();return}const rs=Object.keys(plan.rooms).map(Number).sort((a,b)=>a-b);startRoom(plan.rooms[hot]?hot:rs[0])};
  if(b("pdel"))b("pdel").onclick=()=>{if(confirm("Remove the floor plan from this browser? Unit positions you placed are kept.")){plan=null;try{localStorage.removeItem(KP)}catch(e){}full()}};
  if(window.onPlanAll)holdButton(b("pall"),()=>window.onPlanAll(true),()=>window.onPlanAll(false));
  box.querySelectorAll("svg[data-f]").forEach(svg=>{const fi=+svg.dataset.f;
  const at=ev=>{const pt=svg.createSVGPoint();pt.x=ev.clientX;pt.y=ev.clientY;return pt.matrixTransform(svg.getScreenCTM().inverse())};
  // Gesture (not while placing or moving dots): a click picks the room and opens the little "Place call" window beside
  // the click. Nothing is called from the plan itself, so a slip of the mouse or a double click starts nothing.
  // The school page supplies onPlanPick / onPlanHold / onPlanHoldEnd / onPlanRing / onPlanUnpick.
  let down=null,holdT=0,holding=null,last=null;
  let pick=[];  // the intercom(s) the last press was on
  const info=n=>{const us=pick.length?pick:unitsIn(fi,n);return {room:n,units:us,one:us.length===1}};
  const roomFrom=ev=>{pick=[];const ga=ev.target.closest&&ev.target.closest("g[data-all]");
    if(ga){pick=mates(+ga.dataset.all,true);return +ga.dataset.all}
    const g=ev.target.closest&&ev.target.closest("g[data-u]");
    if(g){const u=units.find(x=>String(x.unit)===g.dataset.u);if(u){const p=where(u);pick=[u];return roomAt(fi,p.x,p.y)||u.room}}  // a dot: that intercom
    const pa=ev.target.closest&&ev.target.closest("polygon[data-a]");  // inside an area drawn for a device (a hall): that device
    if(pa){const u=units.find(x=>String(x.unit)===pa.dataset.a);if(u){pick=[u];return u.room}}
    const q=at(ev),n=roomAt(fi,q.x,q.y);if(n&&unitsIn(fi,n).length)return n;
    let best=null,bd=fsz(plan.floors[fi])*0.06;  // no intercom of its own there (a closet, a corridor): the nearest one, if close
    for(const u of units){const p=where(u);if(!p||p.f!==fi)continue;const d=Math.hypot(p.x-q.x,p.y-q.y);if(d<bd){bd=d;best=u}}
    if(best){const p=where(best);pick=[best];return roomAt(fi,p.x,p.y)||best.room}
    return n};
  const endHold=()=>{clearTimeout(holdT);if(holding){const h=holding;holding=null;if(window.onPlanHoldEnd)window.onPlanHoldEnd(h)}};
  svg.addEventListener("pointerdown",ev=>{
    if(sel||moving||drawing)return;const n=roomFrom(ev);if(!n)return;
    ev.preventDefault();try{svg.setPointerCapture(ev.pointerId)}catch(e){}down={n,t:Date.now()};popAt={x:ev.clientX,y:ev.clientY};hot=n;hotF=fi;hotUs=info(n).units;part()});
  svg.addEventListener("pointerup",ev=>{
    if(holding){endHold();return}clearTimeout(holdT);if(!down)return;const n=down.n;down=null;
    last={n,t:Date.now()};if(window.onPlanPick)window.onPlanPick(info(n))});
  for(const e of ["pointercancel","lostpointercapture"])svg.addEventListener(e,()=>{down=null;endHold()});
  svg.addEventListener("click",ev=>{  // drawing an area; placing or moving a dot
    if(drawing){const q=at(ev);if(drawing.f<0)drawing.f=fi;if(drawing.f===fi)drawing.p.push([Math.round(q.x),Math.round(q.y)]);
      if(drawing.flood&&drawing.f===fi){roomAreas[drawing.room]={f:fi,s:drawing.p.slice()};for(const k in regCache)delete regCache[k];spotCache={};save(KR,roomAreas)}  // filled at once, so it shows
      part();return}
    if(!sel&&!moving)return;
    const g=ev.target.closest&&ev.target.closest("g[data-u]");
    if(g&&!sel){sel=g.dataset.u;part();return}
    if(!sel)return;
    const q=at(ev),F=plan.floors[fi];  // dots sit a little below their spot: store the spot
    const was=place[sel];place[sel]={f:fi,x:Math.round(q.x),y:Math.round(q.y-Math.max(F.x1-F.x0,F.y1-F.y0)*0.011*1.6)};
    if(was&&typeof was.a==="number")place[sel].a=was.a;  // moving a dot keeps the way it faces
    if(was&&was.t)place[sel].t=was.t;  // and where its text is
    save(KU,place);spotCache={};sel=null;part();if(window.onPlanSetup)window.onPlanSetup()});
  });
}
function render(){full()}
// A made-up plan from the units online (a corridor of rooms per floor): to try the map without a DXF,
// and for the videos (the school's own plan must not be published).
function demoDxf(){
  const rooms=[...new Set(units.map(u=>u.room).filter(r=>r>=100))].sort((a,b)=>a-b);
  if(!rooms.length)throw new Error("no units online yet to lay out");
  const fl={};for(const r of rooms)(fl[Math.floor(r/100)]=fl[Math.floor(r/100)]||[]).push(r);
  const W=360,D=300,C=96;let o="0\nSECTION\n2\nENTITIES\n";
  const L=(lay,x1,y1,x2,y2)=>{o+=`0\nLINE\n8\n${lay}\n10\n${x1}\n20\n${y1}\n11\n${x2}\n21\n${y2}\n`};
  const T=(lay,x,y,s)=>{o+=`0\nTEXT\n8\n${lay}\n10\n${x}\n20\n${y}\n40\n24\n1\n${s}\n`};
  for(const f in fl){
    const rs=fl[f],lay="demo"+f,half=Math.ceil(rs.length/2),len=half*W,M=Math.max(len,2*D+C),g=Math.max(2,0.004*M);
    rs.forEach((r,i)=>{const top=i<half,x=(top?i:i-half)*W,y0=top?C/2:-C/2,y1=top?C/2+D:-C/2-D,mid=x+W/2;
      L(lay,x,y0,x,y1);L(lay,x+W,y0,x+W,y1);L(lay,x,y1,x+W,y1);L(lay,x,y0,mid-g,y0);L(lay,mid+g,y0,x+W,y0);
      T(lay,mid-60,(y0+y1)/2,"ROOM "+r)});
    const bl=(rs.length-half)*W;if(bl<len)L(lay,bl,-C/2,len,-C/2);  // a shorter bottom row: close the corridor
    L(lay,0,-C/2,0,C/2);L(lay,len,-C/2,len,C/2);
  }
  return o+"0\nENDSEC\n0\nEOF\n";
}
function showDemo(){
  try{loadText(demoDxf());msg="A demo plan made from the units online, not your building: load your DXF to replace it."}
  catch(e){msg="No demo plan: "+e.message}
  part();
}
// Scripted gestures for the videos (no mouse is recorded): a tap mark shows where the "finger" is.
let tapSvg=null;
function tapAt(n,ms){
  const L=plan&&plan.rooms[n];if(!L)return null;
  const svg=tapSvg=document.getElementById("psvg"+L.f),F=plan.floors[L.f],r=Math.max(F.x1-F.x0,F.y1-F.y0)*0.02;
  const x=L.x+r*3,y=L.y,c=document.createElementNS("http://www.w3.org/2000/svg","circle");
  c.setAttribute("cx",x);c.setAttribute("cy",y);c.setAttribute("r",r);c.setAttribute("fill","rgba(200,40,40,.45)");
  c.setAttribute("pointer-events","none");svg.appendChild(c);setTimeout(()=>c.remove(),ms);
  const p=svg.createSVGPoint();p.x=x;p.y=y;const q=p.matrixTransform(svg.getScreenCTM());return {clientX:q.x,clientY:q.y};
}
function fire(t,c){tapSvg.dispatchEvent(new PointerEvent(t,Object.assign({bubbles:true,pointerId:1,isPrimary:true},c)))}
window.planTest={demo:showDemo,
  press(n,ms){const c=tapAt(n,ms+200);if(!c)return;fire("pointerdown",c);setTimeout(()=>fire("pointerup",c),ms)},
  dbl(n){const c=tapAt(n,700);if(!c)return;fire("pointerdown",c);
    setTimeout(()=>fire("pointerup",c),80);setTimeout(()=>fire("pointerdown",c),220);setTimeout(()=>fire("pointerup",c),300)}};
function loadText(txt){
  try{const p=build(parseDxf(txt));plan=p;floor=0;save(KF,0);for(const k in regCache)delete regCache[k];spotCache={};
    msg=save(KP,p)?"":"Loaded, but too big to keep in this browser: load it again next time.";
  }catch(e){msg="Couldn't read that DXF: "+e.message}
  full();
}
window.planUpdate=us=>{units=us||[];spotCache={};part()};
window.planHot=n=>{hot=n||0;hotUs=[];popAt=null;if(hot&&plan&&plan.rooms[hot])hotF=plan.rooms[hot].f;part()};  // the page can highlight a room (e.g. while ringing it)
// For Setup on the school page: place a device, draw or remove its area, and everything a backup file holds.
// Room areas: start (or switch to) a room. What was filled for it before can be added to or undone.
function startRoom(n){if(!plan||!plan.rooms[n])return;const A=roomAreas[n];
  drawing={u:String(n),room:+n,f:plan.rooms[n].f,p:A&&A.s?A.s.map(q=>q.slice()):[],flood:true};sel=null;moving=false;hot=+n;hotUs=[];hotF=plan.rooms[n].f;part()}
// ---- the area editor: a window of its own (Setup), one floor at a time and large. A room's area is filled by clicking inside it, or
// drawn as an outline; a device without a room gets an outline. An outline's corners can be dragged, added and removed.
function openEditor(dev){
  if(!plan||document.getElementById("aed"))return;
  let fi=plan.floors[hotF]?hotF:0,item=null,mode="fill",open=false,drag=null,pan=null,moved=false,vb=null;const undo=[];
  const ov=document.createElement("div");ov.id="aed";ov.innerHTML=`<div class="side"></div><svg></svg>`;document.body.appendChild(ov);
  const side=ov.firstChild,svg=ov.lastChild;
  const fit=()=>{const F=plan.floors[fi],m=fsz(F)*0.04;vb=[F.x0-m,F.y0-m,F.x1-F.x0+2*m,F.y1-F.y0+2*m]};
  const fresh=()=>{for(const k in regCache)delete regCache[k];spotCache={}};
  const snap=()=>{undo.push(JSON.stringify([roomAreas,areas]));if(undo.length>60)undo.shift()};
  const keep=()=>{save(KR,roomAreas);save(KA,areas);fresh()};
  const cur=()=>!item?null:item.t==="room"?roomAreas[item.n]:areas[item.n];
  const pts=()=>{const A=cur();return A&&A.f===fi&&A.p?A.p:null};
  const setPts=p=>{if(item.t==="room")roomAreas[item.n]={f:fi,p};else areas[item.n]={f:fi,p}};
  const at=ev=>{const pt=svg.createSVGPoint();pt.x=ev.clientX;pt.y=ev.clientY;const q=pt.matrixTransform(svg.getScreenCTM().inverse());return [Math.round(q.x),Math.round(q.y)]};
  const segd=(q,a,b)=>{const dx=b[0]-a[0],dy=b[1]-a[1],l=dx*dx+dy*dy||1,t=Math.max(0,Math.min(1,((q[0]-a[0])*dx+(q[1]-a[1])*dy)/l));return Math.hypot(q[0]-a[0]-t*dx,q[1]-a[1]-t*dy)};
  const pick=(t,n)=>{item={t,n};open=false;const A=cur();mode=t==="dev"||(A&&A.p)?"line":"fill";if(A&&A.f!==undefined&&A.f!==fi&&plan.floors[A.f]){fi=A.f;fit()}draw()};
  function draw(){
    const F=plan.floors[fi],r=vb[2]*0.006,g=regionsFor(fi),A=cur(),P=pts();
    const rooms=Object.keys(plan.rooms).map(Number).filter(n=>plan.rooms[n].f===fi).sort((a,b)=>a-b);
    const devs=units.map(u=>String(u.unit));for(const k in areas)if(!devs.includes(k))devs.push(k);
    let h=`<h2>Room and device areas</h2><button class="go" data-do="done">Done</button><button data-do="undo"${undo.length?"":" disabled"}>Undo (Ctrl+Z)</button>
<h3>Floor</h3>${plan.floors.map((f,i)=>`<button data-fl="${i}" class="${i===fi?"sel":""}">${esc(f.name)}</button>`).join("")}
<h3>Rooms on this floor</h3><div class="list">${rooms.map(n=>`<span class="it${roomAreas[n]?" set":""}${item&&item.t==="room"&&item.n===n?" sel":""}" data-room="${n}">${n}</span>`).join("")}</div>
<h3>Devices: area and view crop</h3><div class="list">${devs.length?devs.map(k=>`<span class="it${areas[k]?" set":""}${item&&item.t==="dev"&&item.n===k?" sel":""}" data-dev="${esc(k)}">${esc(k)}</span>`).join(""):"none"}</div>`;
    if(!item)h+=`<div class="now">Choose a room or a device in the lists above, or click a room on the plan. Green ones are already set by hand.</div>`;
    else if(item.t==="room")h+=`<h3>Room ${item.n}</h3><button data-mode="fill" class="${mode==="fill"?"sel":""}">Fill</button><button data-mode="line" class="${mode==="line"?"sel":""}">Outline</button><button data-do="auto">Back to automatic</button>
<div class="now">${mode==="fill"?`<b>Click inside the room.</b> The space fills up to its walls. Click more spaces to add them (${A&&A.s?A.s.length:0} so far).${A&&A.out?" <b>The last click was not inside closed walls, so nothing was filled: undo it and use Outline.</b>":""}`:
      P?(open?`<b>Click each corner in turn</b> (${P.length} so far). Press Enter, or double-click, when the outline is complete.`:`Outline of ${P.length} corners. <b>Drag a corner</b> to move it, <b>click on a line</b> to add a corner there, <b>double-click a corner</b> to remove it.`):`<b>Click each corner</b> of the room's outline in turn. Use this where Fill runs out through a gap in the walls.`}</div>`;
    else h+=`<h3>Device ${esc(item.n)}</h3><button data-do="rm">Remove its area</button>
<div class="now">${P?(open?`<b>Click each corner in turn</b> (${P.length} so far). Press Enter, or double-click, when the outline is complete.`:`Outline of ${P.length} corners. <b>Drag a corner</b> to move it, <b>click on a line</b> to add a corner there, <b>double-click a corner</b> to remove it.`):`<b>Click each corner</b> of what this device watches, in turn: a hallway, a stretch of yard.`}</div>`;
    h+=`<h3>View</h3><button data-do="zin">Zoom in</button><button data-do="zout">Zoom out</button><button data-do="fit">Whole floor</button>
<div class="keys"><b>Mouse wheel</b> zooms. <b>Right button, drag</b> moves the plan.<br><b>Click</b> fills, or adds a corner.<br><b>Drag a corner</b> moves it.<br><b>Click on a line</b> adds a corner there.<br><b>Double-click or right-click a corner</b> removes it.<br><b>Enter</b> finishes an outline. <b>Backspace</b> takes back its last corner.<br><b>Ctrl+Z</b> undoes. <b>Esc</b> lets go of the room or device.<br>Everything is saved as you go.</div>`;
    side.innerHTML=h;
    svg.setAttribute("viewBox",vb.join(" "));
    let o=item&&item.t==="room"?`<image href="${highlight(fi,item.n)}" x="${F.x0-g.s}" y="${F.y0-g.s}" width="${g.cw*g.s}" height="${g.ch*g.s}" preserveAspectRatio="none"/>`:"";
    o+=`<path class="wall" d="${F.d}" stroke-width="${fsz(F)*0.0012}"/>`;
    for(const k in areas){const B=areas[k];if(B.f===fi&&B.p&&!(item&&item.t==="dev"&&item.n===k))o+=`<polygon class="oth" points="${B.p.map(q=>q.join(",")).join(" ")}" stroke-width="${r*0.25}" stroke-dasharray="${r} ${r*0.8}"/>`}
    for(const n of rooms)o+=`<text class="lbl" x="${plan.rooms[n].x}" y="${plan.rooms[n].y}" font-size="${vb[2]*0.013}">${n}</text>`;
    if(P){o+=open?`<polyline class="cur" style="fill:none" points="${P.map(q=>q.join(",")).join(" ")}" stroke-width="${r*0.35}"/>`:`<polygon class="cur" points="${P.map(q=>q.join(",")).join(" ")}" stroke-width="${r*0.35}"/>`;
      o+=P.map((q,i)=>`<circle class="hd" data-h="${i}" cx="${q[0]}" cy="${q[1]}" r="${r}" stroke-width="${r*0.3}"/>`).join("")}
    if(item&&item.t==="room"&&A&&A.f===fi&&A.s)o+=A.s.map(q=>`<circle class="sd" cx="${q[0]}" cy="${q[1]}" r="${r*0.6}" stroke-width="${r*0.2}"/>`).join("");
    svg.innerHTML=o}
  function close(){document.removeEventListener("keydown",key,true);ov.remove();drawing=null;hot=item&&item.t==="room"?item.n:hot;if(item&&item.t==="room")hotF=fi;full();if(window.onPlanSetup)window.onPlanSetup()}
  function doUndo(){if(!undo.length)return;const d=JSON.parse(undo.pop());roomAreas=d[0];areas=d[1];open=false;keep();draw()}
  function zoom(k,c){c=c||[vb[0]+vb[2]/2,vb[1]+vb[3]/2];const w=Math.max(fsz(plan.floors[fi])*0.04,Math.min(fsz(plan.floors[fi])*1.6,vb[2]*k)),s2=w/vb[2];vb=[c[0]-(c[0]-vb[0])*s2,c[1]-(c[1]-vb[1])*s2,w,vb[3]*s2];draw()}
  function key(ev){
    if(ev.key==="Escape"){if(open){open=false;const P=pts();if(P&&P.length<3){snap();if(item.t==="room")delete roomAreas[item.n];else delete areas[item.n];keep()}}else item=null;draw()}
    else if(ev.key==="Enter"&&open){const P=pts();if(P&&P.length>2){open=false;draw()}}
    else if(ev.key==="Backspace"&&open){const P=pts();if(P&&P.length){snap();P.pop();if(!P.length){if(item.t==="room")delete roomAreas[item.n];else delete areas[item.n];open=false}keep();draw()}}
    else if((ev.ctrlKey||ev.metaKey)&&(ev.key==="z"||ev.key==="Z"))doUndo();
    else return;ev.preventDefault();ev.stopPropagation()}
  document.addEventListener("keydown",key,true);
  side.addEventListener("click",ev=>{const t=ev.target,d=t.dataset;
    if(d.fl!==undefined){fi=+d.fl;item=null;open=false;fit();draw()}
    else if(d.room)pick("room",+d.room);else if(d.dev)pick("dev",d.dev);
    else if(d.mode){mode=d.mode;open=false;draw()}
    else if(d.do==="done")close();else if(d.do==="undo")doUndo();
    else if(d.do==="auto"){snap();delete roomAreas[item.n];open=false;keep();draw()}
    else if(d.do==="rm"){snap();delete areas[item.n];open=false;keep();draw()}
    else if(d.do==="zin")zoom(0.7);else if(d.do==="zout")zoom(1.4);else if(d.do==="fit"){fit();draw()}});
  svg.addEventListener("wheel",ev=>{ev.preventDefault();zoom(ev.deltaY<0?0.8:1.25,at(ev))},{passive:false});
  svg.addEventListener("contextmenu",ev=>ev.preventDefault());
  const dropCorner=i=>{const P=pts();if(!P)return;snap();P.splice(i,1);if(P.length<3&&!open){if(item.t==="room")delete roomAreas[item.n];else delete areas[item.n]}keep();draw()};
  svg.addEventListener("pointerdown",ev=>{moved=false;const hd=ev.target.dataset&&ev.target.dataset.h;
    if(ev.button===2){if(hd!==undefined&&!open){dropCorner(+hd);return}pan={x:ev.clientX,y:ev.clientY,v:vb.slice()};try{svg.setPointerCapture(ev.pointerId)}catch(e){}return}
    if(ev.button===0&&hd!==undefined&&!open){snap();drag=+hd;try{svg.setPointerCapture(ev.pointerId)}catch(e){}}});
  svg.addEventListener("pointermove",ev=>{
    if(pan){const k=pan.v[2]/svg.getBoundingClientRect().width;vb=[pan.v[0]-(ev.clientX-pan.x)*k,pan.v[1]-(ev.clientY-pan.y)*k,pan.v[2],pan.v[3]];moved=true;draw();return}
    if(drag!==null){const P=pts();if(P){P[drag]=at(ev);moved=true;draw()}}});
  svg.addEventListener("pointerup",ev=>{if(pan){pan=null;return}if(drag!==null){drag=null;if(moved)keep();else undo.pop();draw()}});
  svg.addEventListener("dblclick",ev=>{const hd=ev.target.dataset&&ev.target.dataset.h;
    if(open){const P=pts();if(P&&P.length>3){P.pop();}if(P&&P.length>2){open=false;keep();draw()}return}   // the second click of the pair added a corner: take it back
    if(hd!==undefined)dropCorner(+hd)});
  svg.addEventListener("click",ev=>{if(moved||ev.button!==0){moved=false;return}const q=at(ev);
    if(ev.target.dataset&&ev.target.dataset.h!==undefined&&!open)return;
    if(!item){const n=roomAt(fi,q[0],q[1]);if(n)pick("room",n);return}
    if(item.t==="room"&&mode==="fill"){snap();const A=roomAreas[item.n];const sd=A&&A.f===fi&&A.s?A.s.slice():[];sd.push(q);roomAreas[item.n]={f:fi,s:sd};keep();draw();return}
    let P=pts();
    if(!P){snap();setPts([q]);open=true;keep();draw();return}
    if(open){snap();P.push(q);keep();draw();return}
    const tol=vb[2]*0.012;let best=-1,bd=tol;
    for(let i=0;i<P.length;i++){const d=segd(q,P[i],P[(i+1)%P.length]);if(d<bd){bd=d;best=i}}
    if(best>=0){snap();P.splice(best+1,0,q);keep();draw()}});
  fit();if(typeof dev==="string"||typeof dev==="number")pick("dev",String(dev));else draw()}
window.planApi={placed:u=>!!where(u),hasArea:n=>!!areas[n],
  editAreas:openEditor,
  move:()=>{moving=true;sel=null;drawing=null;part()},
  isHome:()=>!sel&&!moving&&!drawing&&(!hot||units.some(u=>cls(u)==="call"||cls(u)==="talk"))&&(!plan||plan.floors.every((F,i)=>{const pv=document.getElementById("pv"+i);
    return !pv||pv._hx===undefined||(Math.abs(pv.scrollLeft-pv._hx)<3&&Math.abs(pv.scrollTop-pv._hy)<3)})),  // nothing picked and no floor scrolled away from its start
  rooms:()=>plan?Object.keys(plan.rooms).map(Number).sort((a,b)=>a-b):[],hasRoomArea:n=>!!roomAreas[n],
  drawRoomArea:n=>startRoom(n),
  delRoomArea:n=>{delete roomAreas[n];save(KR,roomAreas);for(const k in regCache)delete regCache[k];spotCache={};hot=+n;hotUs=[];if(plan&&plan.rooms[n])hotF=plan.rooms[n].f;part()},
  place:n=>{sel=String(n);moving=false;drawing=null;part()},
  drawArea:n=>{drawing={u:String(n),f:-1,p:[]};sel=null;moving=false;part()},
  delArea:n=>{delete areas[n];save(KA,areas);part()},
  data:()=>({plan,place,areas,roomAreas,devs}),
  devs:()=>devs,
  home:()=>{moving=false;sel=null;drawing=null;if(!units.some(u=>cls(u)==="call"||cls(u)==="talk")){hot=0;hotUs=[]}layout(true);part()},  // the normal screen: nothing picked (unless a call is on), every floor scrolled back to its start
  endSetup:()=>{if(moving||sel||drawing){moving=false;sel=null;drawing=null;part()}},  // Setup was closed: no dot stays picked for moving
  addDev:n=>{n=String(n);if(!devs.planned.includes(n))devs.planned.push(n);devs.gone=devs.gone.filter(x=>x!==n);save(KN,devs)},
  delDev:(n,heard)=>{n=String(n);devs.planned=devs.planned.filter(x=>x!==n);if(heard&&!devs.gone.includes(n))devs.gone.push(n);
    delete place[n];delete areas[n];save(KN,devs);save(KU,place);save(KA,areas);spotCache={};if(sel===n)sel=null;part()},
  devSeen:n=>{n=String(n);devs.planned=devs.planned.filter(x=>x!==n);devs.gone=devs.gone.filter(x=>x!==n);save(KN,devs)},  // it is online: installed, or back
  restore:d=>{if(d.plan){plan=d.plan;save(KP,plan)}place=d.place||{};areas=d.areas||{};roomAreas=d.roomAreas||{};devs=d.devs&&d.devs.planned&&d.devs.gone?d.devs:{planned:[],gone:[]};save(KN,devs);save(KU,place);save(KA,areas);save(KR,roomAreas);for(const k in regCache)delete regCache[k];spotCache={};full()}};
window.planLoadText=loadText;  // also used by the scripted check
window.planRoomAt=(fi,x,y)=>roomAt(fi,x,y);  // scripted check
window.planSpots=n=>plan&&plan.rooms[n]?{label:plan.rooms[n],floor:plan.floors[plan.rooms[n].f],spots:doorSpots(plan.rooms[n].f)[n]||[]}:null;  // scripted check
full();
})();)JS";
}

}  // namespace ic
