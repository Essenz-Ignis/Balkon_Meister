const $=id=>document.getElementById(id);
let fuelReference=null;

function fmt(v,d=1){return v===null||v===undefined||Number.isNaN(Number(v))?"—":Number(v).toFixed(d)}
async function api(url,options={}){const r=await fetch(url,options);return r.json()}

async function refresh(){
  try{
    const d=await api("/data"),s=d.state;
    $("bridge").textContent=s.bridge?"MCU ONLINE":"MCU OFFLINE";
    $("bridge").className="status-pill "+(s.bridge?"online":"offline");
    $("weight").textContent=fmt(s.weight,3);
    $("consumed").textContent=fmt(s.fuel_consumed,3);
    $("rate").textContent=fmt(s.fuel_rate_kg_min,3);
    $("event").textContent=s.event||"IDLE";
    $("rpm").textContent=fmt(s.rpm,0);
    $("pwm").textContent=fmt(s.pwm,0);
    $("fan").value=s.pwm??0;
    $("mq7").textContent=fmt(s.mq7,3);
    ["tc1","tc2","tc3","tc4"].forEach((k,i)=>{
      $(k).textContent=fmt(s[k],1);
      const f=s["fault"+(i+1)];
      $("f"+(i+1)).textContent=f?("FAULT 0x"+Number(f).toString(16).toUpperCase()):"OK";
    });
    const ref=s.initial_fuel;
    if(ref!==null){fuelReference=ref;$("fuelbar").style.width=s.weight!==null?Math.max(0,Math.min(100,s.weight/ref*100))+"%":"0%"}
    $("age").textContent=s.age===null?"waiting":`MCU ${fmt(s.age,1)}s ago`;
    draw(d.history||[]);
  }catch(e){$("bridge").textContent="NO DATA";$("bridge").className="status-pill offline"}
}

async function setPWM(v){try{await api("/setpwm?value="+encodeURIComponent(v))}catch(e){}}
async function setFuel(){
  const kg=Number($("fuelInput").value);
  if(!Number.isFinite(kg)||kg<0){alert("Enter a valid fuel mass in kg.");return}
  await api("/fuel/initial",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({kg})});
  refresh();
}
async function setFuelFromScale(){
  await api("/fuel/initial",{method:"POST",headers:{"Content-Type":"application/json"},body:"{}"});
  refresh();
}
async function addFuel(){
  const kg=Number(prompt("Fuel added (kg):","0.500"));
  if(!Number.isFinite(kg)||kg<=0)return;
  await api("/fuel/add",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({kg})});
  refresh();
}
async function eventAction(name){
  await api("/event/"+name,{method:"POST"});
  refresh();
}
function draw(hist){
  const c=$("chart"),ctx=c.getContext("2d"),r=c.getBoundingClientRect(),dpr=devicePixelRatio||1;
  c.width=r.width*dpr;c.height=r.height*dpr;ctx.scale(dpr,dpr);
  ctx.clearRect(0,0,r.width,r.height);
  const series=[1,2,3,4].map(n=>hist.map(x=>x["tc"+n]).filter(v=>v!==null));
  const vals=series.flat().map(Number).filter(Number.isFinite);
  if(!vals.length)return;
  const min=Math.min(...vals),max=Math.max(...vals),pad=(max-min||10)*.1;
  const lo=min-pad,hi=max+pad,w=r.width,h=r.height;
  ctx.font="11px system-ui";ctx.fillStyle="rgba(255,255,255,.45)";
  ctx.fillText(Math.round(hi)+"°C",8,15);ctx.fillText(Math.round(lo)+"°C",8,h-8);
  for(let n=1;n<=4;n++){
    const pts=hist.map((x,i)=>({v:x["tc"+n],i})).filter(p=>p.v!==null);
    if(pts.length<2)continue;
    ctx.beginPath();
    pts.forEach((p,j)=>{const x=45+(w-55)*p.i/Math.max(1,hist.length-1);const y=10+(h-25)*(1-(p.v-lo)/(hi-lo));j?ctx.lineTo(x,y):ctx.moveTo(x,y)});
    ctx.strokeStyle=`hsl(${n*65},70%,65%)`;ctx.lineWidth=2;ctx.stroke();
  }
}
setInterval(refresh,1000);refresh();
