// The watch screens as SVG, 240 x 240. Same measures as firmware/src/displayapp/screens/WatchFaceKids.cpp.
const INK='#2b2b33',CREAM='#fffbf2',WAKE='#f5c542',LATE='#ff8f1f',MONO='font-family="ui-monospace,Menlo,Consolas,monospace" font-weight="700" text-anchor="middle" dominant-baseline="central"';
const glyph=n=>String.fromCharCode(0xe000+n),pic=(n,x,y,size,fill=INK)=>`<text x="${x}" y="${y}" font-family="kids" font-size="${size}" fill="${fill}" text-anchor="middle" dominant-baseline="central">${glyph(n)}</text>`;
// angles in degrees from twelve o'clock; times in seconds, one turn an hour
const on=(cx,cy,r,a)=>[cx+r*Math.sin(a*Math.PI/180),cy-r*Math.cos(a*Math.PI/180)],turn=t=>t/10%360;
const line=(cx,cy,a,r1,r2,w,c,o=1)=>{const[x,y]=on(cx,cy,r1,a),[u,v]=on(cx,cy,r2,a);return`<path d="M${x} ${y}L${u} ${v}" stroke="${c}" stroke-width="${w}" stroke-opacity="${o}" stroke-linecap="round"/>`};
function pie(cx,cy,r,from,to,fill,o=1){const A=turn(from),L=Math.min((to-from)/10,359.9);if(L<=0)return'';const[x,y]=on(cx,cy,r,A),[u,v]=on(cx,cy,r,A+L);return`<path d="M${cx} ${cy}L${x} ${y}A${r} ${r} 0 ${L>180?1:0} 1 ${u} ${v}Z" fill="${fill}" fill-opacity="${o}"/>`}
// A checklist: equal parts of the ring for what is still open. p.done says what isn't.
// Otherwise: the steps with a length, cut to the last hour before leaving so that nothing overlaps, and where the hand is
function slices(p,now){
 if(p.list)return[p.steps.map((s,i)=>({...s,from:3600*i/p.steps.length,to:3600*(i+1)/p.steps.length})).filter((s,i)=>!p.done[i]),0,0];
 const begin=Math.max(p.wake,p.leave-3600),t=Math.min(Math.max(now,begin),p.leave);
 return[[{icon:67,color:WAKE,from:p.wake,to:p.steps[0].from},...p.steps].map(s=>({...s,from:Math.max(s.from,begin)})).filter(s=>s.to>s.from),begin,t]}
/** The ring without the clock, for the corner of the question screen. */
function smallRing(p,now,cx,cy,r){const[all,begin,t]=slices(p,now);return`<circle cx="${cx}" cy="${cy}" r="${r}" fill="#e6e1d8"/>`+all.map(s=>pie(cx,cy,r,s.from,s.to,s.color)).join('')+pie(cx,cy,r+.5,begin,t,CREAM,.8)+`<circle cx="${cx}" cy="${cy}" r="${r*.6}" fill="${CREAM}"/>`+(p.list?'':line(cx,cy,turn(t),0,r,2,INK))}
/** The clock. ring: what is left of the routine as a slim ring, or null. icon: {id,color} beside the hands, or null. */
function clockFace(now,ring,icon){const D=(...a)=>line(120,120,...a),left=ring?slices(ring,now)[0].map(s=>({...s,from:ring.list?s.from:Math.max(s.from,now)})).filter(s=>s.to-s.from>=10):[];let o='<rect width="240" height="240"/>';
 for(const s of left)o+=pie(120,120,119,s.from,s.to,s.color);
 if(left.length)o+='<circle cx="120" cy="120" r="101"/>';
 for(const s of left.slice(ring?.list?0:1))o+=D(turn(s.from),101,119,3,'#000');
 for(let i=0;i<60;i++){const covered=left.some(s=>((i*6-turn(s.from))%360+360)%360<=(s.to-s.from)/10);o+=D(i*6,i%5?114:109,119,i%5?2:4,covered?'#000':i%5?'#808080':'#fff')}
 for(let h=1;h<=12;h++){const[x,y]=on(120,120,84,h*30);o+=`<text x="${x}" y="${y}" fill="#fff" font-size="27" ${MONO}>${h}</text>`}
 const ha=now/120%360,ma=now/10%360,gap=(a,b)=>{const d=Math.abs(a-b)%360;return Math.min(d,360-d)},free=a=>Math.min(gap(a,ha),gap(a,ma));
 if(icon){const[x,y]=on(120,120,44,[180,0,270,90].reduce((a,b)=>free(b)>free(a)?b:a));o+=`<circle cx="${x}" cy="${y}" r="29"/>`+pic(icon.id,x,y,48,icon.color)}
 return o+D(ha,0,48,18,'#000')+D(ha,0,48,12,'#6db3f2')+D(ma,0,100,13,'#000')+D(ma,0,100,7,'#fff')+'<circle cx="120" cy="120" r="9" fill="#fff"/>'}
