'use strict';
const $=id=>document.getElementById(id), select=$('case');
const names=['电源端','F1 左端','F1 右端','C3','C6','TP3','Q1 栅极','C5','反馈','EN1','电源电流'];
const nets=['线材前','USB 输入','保险丝后','开关前','开关后','主控供电'];
const colors=['#a2b6c6','#52d5c4','#95b6ff','#ffc05b','#ee97ec','#91e995','#d7dde2','#969dbb','#00ffaa','#dab966','#ff887d'];
const phases=['按下前','按住 SW1','松手后'], win=['20～90','300～1000','1400～1500'];
const zooms=[['全程',0,1500,600],['启动',99,108,101],['按住',280,1020,600],['松手',1098,1150,1112]];
const defaults=[['','5','5','','',''],['','0','0','1','','0～2'],['','5','5','4.4','','0.2']];
const storageKey='BAT2-tank-dmm-20261216.v2';
let measured=defaults.map(a=>a.slice()),saved=false;
try{const old=JSON.parse(localStorage.getItem(storageKey));if(Array.isArray(old)&&old.length===3&&old.every(a=>Array.isArray(a)&&a.length===6&&a.every(x=>typeof x==='string'&&x.length<20)))measured=old;saved=true}catch{}
const shown=new Set([1,3,4,5,10]);
let idx=0,lead=1,load=1,step=1,zoom=0,time=600,avg=false;
const fmt=(value,d=2)=>Math.abs(value)<0.5*10**(-d)?(0).toFixed(d):value.toFixed(d);
const range=(a,b)=>fmt(a)===fmt(b)?fmt(a):fmt(a)+'～'+fmt(b);
const key=(i=idx)=>D.cases[i][0]+'-'+Math.round(D.leads[lead]*100)+'-'+D.loads[load];
const active=(i=idx)=>D.records[key(i)];
const stageMean=i=>active(i).win[step][0];
const btn=(label,fn,el)=>{let b=document.createElement('button');b.textContent=label;b.onclick=fn;el.append(b);return b};
function toggle(id,v){Array.from($(id).children).forEach((b,i)=>{b.classList.toggle('on',v===i);b.setAttribute('aria-pressed',v===i)})}
function generate(){
 D.cases.forEach((c,i)=>select.add(new Option(c[1],i)));
 select.onchange=()=>{idx=+select.value;render()};
 D.leads.forEach((v,i)=>btn(v.toFixed(2),()=>{lead=i;render()},$('leads')));
 D.loads.forEach((v,i)=>btn(v,()=>{load=i;render()},$('loads')));
 zooms.forEach(([name],i)=>btn(name,()=>{zoom=i;time=zooms[i][3];draw()},$('zoom')));
 phases.forEach((name,i)=>btn(name,()=>{step=i;zoom=0;time=[50,600,1450][i];render()},$('stage')));
 for(let i=0;i<6;i++){
   const n=document.createElement('div');n.className='tile';n.style.setProperty('--c',colors[i]);
   n.innerHTML='<b>'+names[i]+'</b><span class="val"><span id="v'+i+'"></span><em>V</em></span><small>'+nets[i]+'</small>';
   $('rail').append(n)
 }
 for(const i of [0,1,2,3,4,5,10]){
   const label=document.createElement('label');label.style.setProperty('--c',colors[i]);label.style.color=colors[i];
   const chk=document.createElement('input');chk.type='checkbox';chk.checked=shown.has(i);chk.dataset.ch=i;
   chk.onchange=()=>{if(chk.checked)shown.add(i);else shown.delete(i);draw()};
   label.append(chk,document.createTextNode(i===10?'电流':names[i]));$('legend').append(label)
 }
}
const axis={};
function xPos(t){return axis.l+(t-axis.start)*axis.px}
function yPos(v,i){return axis.b-v/(i===10?1.65:5.5)*(axis.b-axis.t)}
function at(t){
 const wave=active().trace;
 let a=0,b=wave.length-1;
 while(b-a>1){const m=(a+b)>>1;if(wave[m][0]<=t)a=m;else b=m}
 const u=wave[a],v=wave[b],f=Math.max(0,Math.min(1,(t-u[0])/(v[0]-u[0])));
 return u.slice(1).map((val,k)=>val+(v[k+1]-val)*f)
}
function trailing(t){
 if(t<=0)return at(0);
 let a=Math.max(t-100,0),last=a,prev=at(a),sum=prev.map(()=>0);
 function integrate(x,arr){for(let i=0;i<arr.length;i++)sum[i]+=(x-last)*(prev[i]+arr[i])/2;prev=arr;last=x}
 for(const row of active().trace){if(row[0]>=t)break;if(row[0]>a)integrate(row[0],row.slice(1))}
 integrate(t,at(t));return sum.map(x=>x/(t-a))
}
function draw(){
 const cv=$('scope'),ctx=cv.getContext('2d'),dpr=window.devicePixelRatio||1,w=cv.clientWidth,h=cv.clientHeight;
 const [,start,end]=zooms[zoom],cw=w<480;
 cv.width=Math.max(1,Math.round(w*dpr));cv.height=Math.max(1,Math.round(h*dpr));ctx.scale(dpr,dpr);
 const l=cw?25:32,r=w-(cw?31:42),t=28,b=h-27;
 Object.assign(axis,{l,r,t,b,start,end,px:(r-l)/(end-start)});
 const line=(x1,y1,x2,y2,color,dash=[])=>{ctx.beginPath();ctx.moveTo(x1,y1);ctx.lineTo(x2,y2);ctx.setLineDash(dash);ctx.strokeStyle=color;ctx.lineWidth=1;ctx.stroke()};
 ctx.font=(cw?'10':'12')+'px system-ui';ctx.textBaseline='middle';ctx.fillStyle='#14414a';
 ctx.fillRect(Math.max(l,xPos(100)),t,Math.min(r,xPos(1100))-Math.max(l,xPos(100)),b-t);
 for(let i=0;i<=5;i++){const y=yPos(i,0);line(l,y,r,y,'#30505d');ctx.fillStyle='#c9dce3';ctx.textAlign='right';ctx.fillText(i,l-6,y);
   if(shown.has(10)){ctx.textAlign='left';ctx.fillStyle=colors[10];ctx.fillText((i*.3).toFixed(1),r+4,y)}}
 const div=cw?4:6;
 for(let j=0;j<=div;j++){const ti=start+(end-start)*j/div,x=xPos(ti);line(x,t,x,b,'#2a4b57',[3,4]);ctx.textAlign='center';ctx.fillStyle='#cfdee6';ctx.fillText(+ti.toFixed(2),x,b+15)}
 ctx.fillStyle='#d9e7ed';ctx.textAlign='left';ctx.fillText('V',4,13);ctx.textAlign='right';ctx.fillText('ms',w-2,b+15);
 if(shown.has(10)){ctx.fillStyle=colors[10];ctx.fillText('A',w-5,13)}
 for(const [ti,txt] of [[100,'按下'],[1100,'松开']]){
  const x=xPos(ti);if(x<l||x>r)continue;
  line(x,t,x,b,'#bfd6df',[3,4]);ctx.fillStyle='#cfdee6';ctx.textAlign='left';ctx.fillText(txt,x+3,13)
 }
 if(zoom===2){ctx.fillStyle='#cfdee6';ctx.textAlign='left';ctx.fillText('SW1 持续按住',l,13)}
 ctx.save();ctx.beginPath();ctx.rect(l,t,r-l,b-t+2);ctx.clip();
 for(const i of shown){
  ctx.strokeStyle=colors[i];ctx.lineWidth=i===10?1.6:2.2;ctx.setLineDash(i===10?[6,3]:i===0?[4,3]:[]);ctx.beginPath();ctx.moveTo(l,yPos(at(start)[i],i));
  for(const row of active().trace){if(row[0]>end)break;if(row[0]>=start)ctx.lineTo(xPos(row[0]),yPos(row[i+1],i))}
  ctx.lineTo(r,yPos(at(end)[i],i));ctx.stroke()
 }
 ctx.restore();const x=xPos(time),raw=at(time),v=avg?trailing(time):raw;
 line(x,t,x,b,'#ffffff');
 for(const i of shown){ctx.beginPath();ctx.fillStyle=colors[i];ctx.arc(x,yPos(raw[i],i),3.6,0,Math.PI*2);ctx.fill()}
 $('time').textContent=time.toFixed(zoom===1?3:1)+' ms';$('key').textContent=time<100?'按下前':time<1100?'按住中':'已松开';
 for(let i=0;i<6;i++)$('v'+i).textContent=fmt(v[i]);
 $('amps').textContent=fmt(v[10]*1000,1)+' mA';$('gate').textContent=fmt(v[6])+' V';$('vina').textContent=fmt(v[7])+' V';
 const slider=$('cursor');slider.min=start;slider.max=end;slider.value=time;
 $('avg').classList.toggle('on',avg);$('avg').setAttribute('aria-pressed',avg);$('avg').textContent=avg?'已取前 100 ms 均值':'读数取前 100 ms 均值';toggle('zoom',zoom)
}
function parseReading(s){
 const p=s.trim().replaceAll('，','.').match(/^(?:约|≈)?\s*(\d+(?:\.\d*)?|\.\d+)\s*(?:[~～至—-]\s*(\d+(?:\.\d*)?|\.\d+))?\s*[vV]?$/);
 if(!p)return null;
 const a=+p[1],b=+(p[2]||p[1]);return a<=b&&b<=20?[a,b]:null
}
function save(){
 try{localStorage.setItem(storageKey,JSON.stringify(measured));saved=true}catch{saved=false}
}
function delta(k){
 const s=measured[step][k],iv=parseReading(s),sim=stageMean(idx)[k];
 const cell=$('df'+k);cell.className='';
 if(!iv){cell.textContent=s.trim()?'格式?':'—';return}
 const d=sim-Math.max(iv[0],Math.min(iv[1],sim));
 cell.textContent=(d>.0049?'+':'')+fmt(d);
 if(Math.abs(d)>.3)cell.className='diff'
}
function meter(){
 const [m,a,b]=active().win[step];toggle('stage',step);
 $('measuretext').textContent=phases[step]+' · '+win[step]+' ms，单位 V。可输入单值或区间，如 4.4、0～2。差值为仿真均值减实测，落入区间记 0。';
 $('measrows').replaceChildren();
 for(let k=0;k<6;k++){
   const row=$('measrows').insertRow();[names[k],fmt(m[k]),range(a[k],b[k])].forEach(s=>row.insertCell().textContent=s);
   const f=document.createElement('input');f.className='edit';f.setAttribute('aria-label',names[k]+'实测电压');f.placeholder='未测';f.maxLength=18;f.value=measured[step][k];
   f.oninput=()=>{measured[step][k]=f.value;delta(k);save();matrix();guide()};
   row.insertCell().append(f);row.insertCell().id='df'+k;delta(k)
 }
 $('stored').textContent=(saved?'修改会保存在此浏览器，建议导出备份。':'浏览器未开放本地存储，请导出备份。')+' 橙色只提示差值超过 0.30 V。';guide()
}
function guide(){
 const m=stageMean(idx),left=parseReading(measured[step][1]),right=parseReading(measured[step][2]);
 let g='';
 if(left&&left[1]<.5 && m[1]>4)g='实测 F1 左端接近 0 V，当前仿真仍为 '+fmt(m[1])+' V。仅这个工况不能解释输入端掉电。';
 else if(m[1]<.5&&m[0]>4)g='模拟电源端保持 5 V，F1 左端却接近 0 V。该工况把压降放在线材或插座回路，需用独立的电源端读数验证。';
 else if(m[1]<.5&&m[0]<.5)g='模拟电源端与 F1 左端都接近 0 V。短时重试会被万用表平均掉，展开曲线看有无恢复脉冲。';
 else if(m[1]>4&&m[2]<.5)g='模型中压降集中在 F1 前后，需要比较两端同步读数。';
 else if(m[5]<3&&step===1)g='TP3 低于 3 V。对照 C3 与 C6，沿路径找最早掉压的节点。';
 else g='对照时请先看 F1 左端，再看 C3、C6 和 TP3。松手后未运行保持程序的板子会掉电。';
 if(left&&right&&left[1]<.5&&right[1]<.5)g+=' 若要区分供电关断和接触问题，关键缺失量是线材前的电源输出。';
 $('guide').textContent=g
}
function matrix(){
 $('mathelp').textContent=phases[step]+' · '+win[step]+' ms 的时间均值，'+D.loads[load]+' mA，回路 '+D.leads[lead].toFixed(2)+' Ω。点击状态名切换波形。';
 $('mat').replaceChildren();const row=$('mat').insertRow();row.className='ref';
 ['实测记录',...measured[step],'—','—'].forEach(s=>row.insertCell().textContent=s||'—');
 D.cases.forEach((cs,k)=>{
   const [m,a,b]=active(k).win[step],tr=$('mat').insertRow();if(k===idx)tr.className='sel';
   btn(cs[1],()=>{idx=k;time=[50,600,1450][step];zoom=0;render();$('wave').scrollIntoView({block:'start'})},tr.insertCell());
   [...m.slice(0,6).map(v=>fmt(v)),fmt(1000*m[10],1),range(a[1],b[1])].forEach(s=>tr.insertCell().textContent=s)
 })
}
function render(){
 select.value=String(idx);toggle('leads',lead);toggle('loads',load);$('desc').textContent=D.cases[idx][2];
 const r=active().recover;
 $('led').textContent=(r.length?'VBUS 有 '+r.length+' 次从低于 3.05 V 回升到 3.4 V 以上，首次约在 '+r[0].toFixed(1)+' ms。':'此工况在模拟期间未出现 VBUS 深度掉电后恢复。')+'D1 由 U2 的 CHG 引脚控制。恢复供电可能伴随闪灯，模型不能预测实际闪灯次数。';
 meter();matrix();draw()
}
function download(name,text,type='text/plain'){
 const u=URL.createObjectURL(new Blob([text],{type:type+';charset=utf-8'})),a=document.createElement('a');a.href=u;a.download=name;document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(u),3000)
}
function toCSV(suffix,rows){
 const enc=v=>'"'+String(v).replaceAll('"','""')+'"';
 download('BAT2-'+key()+'-'+suffix+'.csv','\ufeff'+rows.map(r=>r.map(enc).join(',')).join('\r\n'),'text/csv')
}
function safe(s){return !s.trim()?'':parseReading(s)?s:'格式错误'}
$('csv').onclick=()=>toCSV('trace',[['ms',...D.tags],...active().trace]);
$('cir').onclick=()=>{
 const params={...D.cases[idx][3],lead:D.leads[lead],iload:D.loads[load]/1000};
 const s=net.replace(/\* BEGIN[\s\S]*?\* END/,part=>part.replace(/(\w+)=([^\s]+)/g,(all,k)=>Object.hasOwn(params,k)?k+'='+params[k]:all));
 download('BAT2-'+key()+'.cir',s)
};
$('readout').onclick=()=>{
 const rows=[['场景','回路 Ω','负载 mA','阶段','时间 ms','测点','均值 V','最小 V','最大 V','实测 V']];
 active().win.forEach(([m,a,b],j)=>{for(let i=0;i<6;i++)rows.push([D.cases[idx][1],D.leads[lead],D.loads[load],phases[j],win[j],names[i],m[i],a[i],b[i],safe(measured[j][i])])});toCSV('measure',rows)
};
$('exportAll').onclick=()=>{
 const rows=[['状态','回路 Ω','负载 mA','时间 ms',...D.tags.slice(0,6),'电流均值 mA','F1左最小 V','F1左最大 V'],['实测',D.leads[lead],D.loads[load],win[step],...measured[step].map(safe),'','','']];
 D.cases.forEach((cs,k)=>{const [m,a,b]=active(k).win[step];rows.push([cs[1],D.leads[lead],D.loads[load],win[step],...m.slice(0,6),fmt(m[10]*1000,3),a[1],b[1]])});
 toCSV('matrix-'+step,rows)
};
$('reset').onclick=()=>{idx=0;lead=1;load=1;step=1;zoom=0;time=600;avg=false;shown.clear();document.querySelectorAll('#legend input').forEach(c=>{const k=+c.dataset.ch;c.checked=[1,3,4,5,10].includes(k);if(c.checked)shown.add(k)});render()};
$('restore').onclick=()=>{measured[step]=defaults[step].slice();save();meter();matrix()};
$('clear').onclick=()=>{measured[step]=Array(6).fill('');save();meter();matrix()};
$('avg').onclick=()=>{avg=!avg;draw()};
$('cursor').oninput=e=>{time=+e.target.value;draw()};
function point(e){time=Math.max(axis.start,Math.min(axis.end,axis.start+(e.clientX-$('scope').getBoundingClientRect().left-axis.l)/axis.px));draw()}
$('scope').onpointerdown=e=>{e.target.setPointerCapture(e.pointerId);point(e)};
$('scope').onpointermove=e=>{if(e.target.hasPointerCapture(e.pointerId))point(e)};
$('board').onclick=()=>{document.querySelector('dialog img').src=$('board').src;$('photo').showModal()};
$('close').onclick=()=>$('photo').close();
window.addEventListener('resize',draw);
for(const el of document.querySelectorAll('[data-demo]'))el.onclick=()=>{
 idx=D.cases.findIndex(row=>row[0]===el.dataset.demo);lead=1;load=D.loads.indexOf(Number(el.dataset.ma||150));step=1;zoom=0;time=600;avg=false;
 shown.clear();document.querySelectorAll('#legend input').forEach(c=>{const k=+c.dataset.ch;c.checked=[0,1,3,5,10].includes(k);if(c.checked)shown.add(k)});
 render();$('wave').scrollIntoView({block:'start'})
};
generate();render();
