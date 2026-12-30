const palettes=[['Amethyst',274],['Midnight',225],['Glacier',201],['Lagoon',181],['Emerald',151],['Sage',97],['Amber',36],['Sunset',13],['Ruby',350],['Rose',323],['Orchid',295],['Slate',215],...spectrum];
const scenes=['Silk waves','Stardust','Aurora','Classic','Gradient'];
const defaults={scene:0,color:0,sat:90,light:85,glass:true,motion:true,drift:true,driftVersion:1};
let look={...defaults,...prefs.look},editLook=null,lookRow=0,visibleSky=true;
// Earlier releases saved idle drift off as part of every appearance edit.
if(!prefs.look?.driftVersion)look.drift=true;
const sky=$('#sky'),reduceMotion=matchMedia('(prefers-reduced-motion: reduce)');
let previousScene=-1,lastTone='',resumeDrift=0;
const sceneURLs=['sky0.webp','sky1.webp','sky2.webp','sky3.webp'].map(path=>new URL(path,document.currentScript.src).href);
function syncDrift(){
 const enabled=!dash.eco&&look.drift&&look.scene<3&&!reduceMotion.matches;
 sky.classList.toggle('drifting',enabled);
 sky.classList.toggle('paused',!visibleSky||document.hidden||!!resumeDrift||resting)
}
// A moving background redraws the whole screen 60 times a second. Two minutes after the last press nobody is choosing, so let the TV rest.
const REST=120000;
let resting=false,restTimer=0;
function rest(){
 const left=lastInput+REST-performance.now();
 if(left>0){restTimer=setTimeout(rest,Math.ceil(left));return}
 restTimer=0;resting=true;syncDrift()
}
let driftDue=0,lastInput=-Infinity;
function resumeWhenQuiet(){
 const left=driftDue-performance.now();
 if(left>0){resumeDrift=setTimeout(resumeWhenQuiet,Math.ceil(left));return}
 resumeDrift=0;syncDrift()
}
function pauseDrift(){
 lastInput=performance.now();
 if(resting){resting=false;syncDrift()}
 if(!restTimer)restTimer=setTimeout(rest,REST);
 if(!sky.classList.contains('drifting'))return;
 driftDue=performance.now()+280;
 if(resumeDrift)return;
 sky.classList.add('paused');
 resumeDrift=setTimeout(resumeWhenQuiet,280)
}
function skyVisibility(v){
 visibleSky=v;
 if(!v){clearTimeout(resumeDrift);resumeDrift=0}
 syncDrift()
}
restTimer=setTimeout(rest,REST);
document.addEventListener('visibilitychange',syncDrift);
document.addEventListener('pointerdown',pauseDrift,{passive:true});
reduceMotion.addListener(syncDrift);
function applyLook(){
 if(typeof tileStyle==='function')tileStyle()
 document.body.classList.toggle('glass',look.glass);
 document.body.classList.toggle('motion',!dash.eco&&look.motion);
 if(previousScene!==look.scene){
  previousScene=look.scene;
  sky.style.setProperty('--scene',sceneURLs[look.scene]?'url("'+sceneURLs[look.scene]+'")':'none')
 }
 syncDrift();
 const key=[look.scene===3,look.color,look.sat,look.light].join('/');
 if(key===lastTone)return;
 lastTone=key;
 const hue=palettes[look.color][1],sat=look.color===11?look.sat*.16:look.sat;
 const tone=(delta,b)=>'hsl('+((hue+delta+360)%360)+','+sat+'%,'+(b*look.light/100)+'%)';
 const classic=look.scene===3;
 const veil=Math.max(0,Math.min(.54,(look.light-50)*.0072))*(hue>=30&&hue<=205?1:.53);
 sky.style.setProperty("--veil",veil);

 sky.style.background=classic?'radial-gradient(ellipse at 65% 48%,'+tone(4,51)+','+tone(0,33)+' 46%,'+tone(-3,11)+')':
 'radial-gradient(ellipse at 20% 85%,'+tone(-27,36)+',transparent 67%),radial-gradient(ellipse at 86% 12%,'+tone(10,41)+',transparent 74%),'+tone(-10,8);

}
const lookFields=[['Background','scene',scenes],['Color','color',palettes.map(x=>x[0])],['Saturation','sat',100],['Brightness','light',155],['Glass tiles','glass'],['Focus motion','motion'],['Background motion','drift'],['Reset appearance'],['Save changes']];
// Explicit hit targets; clicking the row still cycles forwards, while the arrows choose direction.
function stepArrows(node,value,change){
 const make=(glyph,dir,label)=>{const b=document.createElement('button');b.type='button';b.className='stepArrow';b.textContent=glyph;b.tabIndex=-1;b.setAttribute('aria-label',label);b.onclick=e=>{e.stopPropagation();change(dir)};return b};
 node.append(make('‹',-1,'Previous value'),document.createTextNode(value),make('›',1,'Next value'))
}
function drawLook(){
 $('#look').classList.remove('denseStyles');
 const root=$('#look');root.textContent='';
 const h=document.createElement('h1');h.textContent='Appearance';root.appendChild(h);
 lookFields.forEach(([label,key,values],i)=>{
  const row=el(root,'setting'+(lookRow===i?' focus':''),label);
  row.onclick=()=>{lookRow=i;lookKey(23)};
  if(!key)return;
  const slider=typeof values==='number',value=look[key];
  const txt=document.createElement('span');row.appendChild(txt);
  if(values&&!slider)stepArrows(txt,values[value],d=>{lookRow=i;lookKey(d<0?21:22)});else txt.textContent=slider?value+'%':value?'On':'Off';
  if(key==='color'){const swatch=document.createElement('i');swatch.style.background='hsl('+palettes[value][1]+','+(value===11?15:80)+'%,55%)';txt.prepend(swatch)}
  if(slider){
   row.classList.add('slider');const input=document.createElement('input');input.type='range';input.min=key==='sat'?0:5;input.max=values;input.step=1;input.value=value;input.tabIndex=-1;input.setAttribute('aria-label',label);
   input.onclick=e=>e.stopPropagation();input.oninput=()=>{lookRow=i;look[key]=Number(input.value);txt.textContent=input.value+'%';applyLook()};input.onchange=drawLook;row.appendChild(input)
  }
 });
 const hint=document.createElement('small');hintFor(hint,'←  →  Adjust     ·     OK  Select     ·     Back  Cancel');root.appendChild(hint)
}
function openLook(){editLook={...look};pauseDrift();lookRow=0;document.body.classList.add('tuning');drawLook()}
function closeLook(commit){
 if(!commit)look=editLook;
 editLook=null;document.body.classList.remove('tuning');$('#look').textContent='';applyLook();
 if(commit){save();toast('Appearance saved')}
}
function lookKey(k){
 if(k===4){closeLook(false);return}
 const [,key,values]=lookFields[lookRow];
 if(k===19||k===20){
  const rows=$('#look').querySelectorAll('.setting');
  rows[lookRow].classList.remove('focus');
  lookRow=Math.max(0,Math.min(lookFields.length-1,lookRow+(k===19?-1:1)));
  rows[lookRow].classList.add('focus');return
 }
 else if(k===23&&lookRow===8){closeLook(true);return}
 else if(k===23&&lookRow===7)look={...defaults};
 else if(key&&[21,22,23].includes(k)){
  const dir=k===21?-1:1;
  if(typeof values==='number'){
   if(k===23){lookKey(20);return}
   else {
    const input=$('#look').querySelectorAll('.setting')[lookRow].querySelector('input');
    input.value=look[key]+dir;input.oninput();return
   }
  }else if(values)look[key]=(look[key]+dir+values.length)%values.length;
  else look[key]=!look[key]
 }else return;
 applyLook();drawLook()
}
applyLook()
