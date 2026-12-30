'use strict';
const cove=(name,...args)=>{const s=chrome.webview.hostObjects.sync.cove.ask(name,JSON.stringify(args));return s?JSON.parse(s):null};
const $=id=>document.getElementById(id),bar=$('bar'),sheet=$('sheet'),note=$('note'),field=$('address');
// The same drawings as the TV version, and one more from Lucide (ISC License) for full screen.
const icons={back:'M21,12H3M11,4L3,12L11,20',forward:'M3,12H21M13,4L21,12L13,20',home:'M3,10L12,2.8L21,10V21H14.6V14H9.4V21H3Z',reload:'M20,10A8.2,8.2 0,1 0,19.2,16M20,4V10H14',
 tile:'M3,3H10V10H3ZM3,14H10V21H3ZM14,14H21V21H14ZM14,6.5H21M17.5,3V10',full:'M8 3H5a2 2 0 0 0-2 2v3M21 8V5a2 2 0 0 0-2-2h-3M3 16v3a2 2 0 0 0 2 2h3M16 21h3a2 2 0 0 0 2-2v-3',
 menu:'M12,5h0.01M12,12h0.01M12,19h0.01',power:'M12,2V11M6.5,5.8A8.5,8.5 0,1 0,17.5,5.8'};
for(const [id,path] of Object.entries(icons))$(id).innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true"><path d="'+path+'"/></svg>';
for(const b of bar.querySelectorAll('[title]'))b.ariaLabel=b.title.replace(/ \(.+/,'');
{const i=document.createElement('i');i.textContent='Ad blocker · ';$('shield').append(i,document.createElement('span'))}
const LINES='input:not([type=checkbox]),textarea';
let now={},about={},open=null,overlayMode=false,asking=null,ticking=0,noteTimer=0,base=0,since=0;

function say(text){note.textContent=text;note.hidden=false;clearTimeout(noteTimer);noteTimer=setTimeout(()=>{note.hidden=true},4500)}
const time=s=>{s=Math.max(0,Math.floor(s));const h=Math.floor(s/3600),m=Math.floor(s/60)%60;return (h?h+':'+String(m).padStart(2,'0'):m)+':'+String(s%60).padStart(2,'0')};
function clock(){
 const at=Math.min(now.duration||0,base+(performance.now()-since)/1000*(now.rate||0)),b=$('clock');
 // In full screen this takes over from the strip at the top of the video.
 const shown=now.tracked||overlayMode&&now.media;
 b.hidden=!shown;
 if(shown)b.textContent=(now.season>0?'S'+now.season+' E'+now.episode:'Set episode')+(now.duration>0?'  ·  '+time(at)+' / '+time(now.duration):'')
}
function paint(s){
 now=s;base=s.position;since=performance.now();
 if(document.activeElement!==field)field.value=s.edit;
 $('back').disabled=!s.back;$('forward').hidden=!s.forward;$('tile').disabled=!s.url;
 // While a title waits for its page, the TV version's green button takes the tile's place.
 $('tile').hidden=!!s.source;$('source').hidden=!s.source;$('source').disabled=!s.url;
 $('shield').lastChild.textContent=s.blocker;$('home').title=s.shortcut?'Back to '+s.shortcut:'Home (Alt+Home)';
 clearInterval(ticking);ticking=(s.tracked||s.media)&&s.rate>0?setInterval(clock,1000):0;clock()
}
// The sheet takes the space it needs below the bar.
function fit(){if(open){sheet.style.height='auto';const h=sheet.scrollHeight+2;sheet.style.height='';cove('panel',h)}}
function show(title,parts,again){
 steer=null;
 sheet.replaceChildren();
 const h=document.createElement('h2');h.textContent=title;sheet.append(h,...parts);
 sheet.hidden=false;open=again||(()=>{});fit();sheet.scrollTop=0;
 (sheet.querySelector('[data-first]')||sheet.querySelector('button,input,textarea'))?.focus();padLine()
}
let steer=null;
function shut(){if(!open)return false;open=null;steer=null;sheet.hidden=true;sheet.replaceChildren();cove('panel',0);if(padBar)$(selected).focus();else cove('leave');return true}
const words=t=>{const p=document.createElement('p');p.textContent=t;return p};
function list(items){
 const d=document.createElement('div');d.className='list';
 for(const [name,note,act] of items){
  const b=document.createElement('button');b.append(name);
  if(note){const s=document.createElement('small');s.textContent=note;b.append(s)}
  b.onclick=act;d.append(b)
 }
 return d
}
function row(...parts){
 const d=document.createElement('div');d.className='row';
 for(const p of parts){if(Array.isArray(p)){const b=document.createElement('button');b.textContent=p[0];b.onclick=p[1];d.append(b)}else d.append(p)}
 return d
}
function menu(){
 if(open){shut();return}
 const site=cove('site')||{};
 about=cove('ready');
 show(site.host||'Cove Player',[list([
  ['Ad blocker',now.blocker,blocker],
  ['Homepage',about.uses||'Start page',homepage],
  ['Night light','Adjust warmth and schedule',nightLight],
  ['Search results',about.lite?'Lite, text only':'Standard, with pictures',()=>{about.lite=cove('lite');again(menu)}],
  site.host&&['Lite feeds on '+site.host,site.lite?'On. Pauses silent previews.':'Off',()=>{cove('siteLite',!site.lite);cove('reload');again(menu)}],
  now.url&&['Set as My List source','Cove opens it when you choose a title',()=>{shut();cove('source')}],
  ['Add this page to Cove','Puts a tile on the home screen',pin],
  ['Full screen','F11',()=>{shut();cove('full')}],
  ['Clear cached files','Keeps you signed in',()=>{shut();cove('clear')}],
  ['Check for updates','Version '+about.version+(about.store?', Microsoft Store':', experimental'),()=>{shut();cove('update')}],
  ['About Cove Player','Privacy and notices',()=>{const p=document.createElement('pre');p.textContent=cove('about');p.tabIndex=0;show('Privacy and notices',[row(['Back',()=>again(menu)]),p])}]
 ].filter(Boolean))])
}
function again(f){open=null;f()}
function nightLight(){
 const s=cove('night'),modes=['Off','On','Scheduled'];
 const time=n=>String(Math.floor(n/60)).padStart(2,'0')+':'+String(n%60).padStart(2,'0');
 const change=(key,value)=>{cove('nightSet',{...s,[key]:value});again(nightLight)};
 const adjust=(label,value,key,down,up)=>{const b=document.createElement('b');b.textContent=label+' · '+value;return row(['‹',()=>change(key,down)],b,['›',()=>change(key,up)])};
 show('Night light',[
  adjust('Mode',modes[s.mode],'mode',(s.mode+2)%3,(s.mode+1)%3),
  adjust('Intensity',s.strength+'%','strength',Math.max(0,s.strength-5),Math.min(100,s.strength+5)),
  adjust('Starts',time(s.start),'start',(s.start+1425)%1440,(s.start+15)%1440),
  adjust('Ends',time(s.end),'end',(s.end+1425)%1440,(s.end+15)%1440),
  row(['Back',()=>again(menu)])
 ],nightLight)
}
function homepage(){
 const i=document.createElement('input');i.value=about.uses;i.placeholder='A website';i.spellcheck=false;
 const save=v=>{if(cove('homepage',v)){shut();say('Homepage saved')}else say('Enter a website')};
 i.onkeydown=e=>{if(e.key==='Enter')save(i.value)};
 show('Homepage',[row(i,['Save',()=>i.value.trim()?save(i.value):say('Enter a website')]),
  list([['Start page','A search field from Cove',()=>save('')],about.homepage&&['Use '+new URL(about.homepage).host,'The one this version comes with',()=>save('default')]].filter(Boolean))])
}
function pin(){
 const i=document.createElement('input');i.value=now.title||'';i.maxLength=256;i.placeholder='Name';
 const add=()=>{shut();cove('pin',i.value)};
 i.onkeydown=e=>{if(e.key==='Enter')add()};
 show('Add this page to Cove',[row(i,['Add',add])])
}
function blocker(){
 const s=cove('shield');
 const change=(name,...args)=>{cove(name,...args);again(blocker)};
 show('Ad blocker',[list([
  [s.on?'Turn off':'Turn on',s.on?'On':'Off',()=>change('shieldOn',!s.on)],
  now.url&&[s.open?'Block ads on this site':'Allow ads on this site',new URL(now.url).host,()=>change('shieldSite',!s.open)],
  ['Filter lists',s.lists.filter(l=>l.on).length+' in use',lists],
  ['Your own filters',s.own.trim()?'In use':'None',own],
  ['Update lists','Done by itself every four days',()=>change('shieldUpdate')]
 ].filter(Boolean)),words('Sites can change how they show adverts, so some may still appear.')],blocker)
}
function lists(){
 const s=cove('shield'),on=new Set(s.lists.filter(l=>l.on).map(l=>l.id));
 const draw=()=>show('Filter lists',[list(s.lists.map(l=>[l.name,on.has(l.id)?'On':'Off',e=>{on.has(l.id)?on.delete(l.id):on.add(l.id);e.currentTarget.lastChild.textContent=on.has(l.id)?'On':'Off'}])),
  row(['Save',()=>{shut();cove('shieldLists',[...on])}],['Cancel',()=>again(blocker)])]);
 draw()
}
function own(){
 const t=document.createElement('textarea');t.value=cove('shield').own;t.spellcheck=false;
 show('Your own filters',[words('One filter on each line, in the same style as EasyList and uBlock Origin.'),t,row(['Save',()=>{shut();cove('shieldOwn',t.value)}],['Cancel',()=>again(blocker)])])
}
function askLists(){
 if(open)return;
 const answer=ids=>{cove('asked');shut();if(ids)cove('shieldLists',ids)};
 show('Add uBlock Origin’s filters?',[words('Cove Player already blocks ads and trackers. uBlock Origin’s lists cover more sites. They are made by its volunteers under the GPL and are downloaded from ublockorigin.github.io.'),
  row(['Add them',()=>answer([...cove('shield').lists.filter(l=>l.on).map(l=>l.id),'ublock'])],['Not now',()=>answer(null)])])
}
function offer(o){
 show('Cove Player '+o.version+' is ready',[words((o.beta?'This is a beta. ':'')+'The download is '+Math.max(1,Math.round(o.size/1048576))+' MB and is checked before it opens. Cove Player closes and opens again.'),
  row(['Install',()=>{shut();cove('install')}],['Not now',shut])])
}
/** For a controller, as on TVs: nothing changes until A saves it. From the time over a video it goes back to the video. */
function steerEpisode(over){
 const known=now.counts&&typeof now.counts==='object'?now.counts:{},most=Math.max(0,...Object.keys(known).map(Number)),last=s=>most?Number(known[s])||0:9999;
 let s=Math.max(1,now.season),e=Math.max(1,now.episode);
 const big=document.createElement('p'),names=padSony?['Cross','Circle']:['A','B'];big.className='steer';
 const draw=()=>{big.textContent='S'+s+' E'+e};draw();
 const leave=()=>{shut();if(over){navigateBar(false);cove('tuck')}};
 show('What are you watching?',[big,words('Up and down: episode   ·   Left and right: season   ·   '+names[0]+': save   ·   '+names[1]+': cancel')]);
 // Only the number changes, so nothing else is lit.
 document.activeElement?.blur();
 steer=k=>{
  if(k===4){leave();return}
  if(k===23){now.season=s;now.episode=e;cove('episode',s,e);leave();return}
  if(k===21||k===22){let to=s+(k===22?1:-1);while(to>0&&to<=(most||999)&&!last(to))to+=k===22?1:-1;if(to>0&&to<=(most||999)){s=to;e=Math.min(e,last(s))}}
  else e=Math.max(1,Math.min(last(s)||1,e+(k===19?1:-1)));
  draw()
 }
}
function episode(over=false){
 if(over||Date.now()-padAt<600){steerEpisode(over);return}
 if(!(now.season>0)){now.season=now.episode=1;cove('episode',1,1);clock()}
 const known=now.counts&&typeof now.counts==='object'?now.counts:{},most=Math.max(0,...Object.keys(known).map(Number)),count=s=>Number(known[s])||0;
 const set=(s,e)=>{
  if(e<1){if(s<2)return;s--;e=count(s)||1}
  else if(count(s)&&e>count(s)){if(!count(s+1))return;s++;e=1}
  if(s<1||most&&s>most)return;
  now.season=s;now.episode=e;cove('episode',s,e);a.textContent='Season '+s;b.textContent='Episode '+e;clock()
 };
 const a=document.createElement('b'),b=document.createElement('b');a.textContent='Season '+now.season;b.textContent='Episode '+now.episode;
 show('What are you watching?',[row(['−',()=>set(now.season-1,1)],a,['+',()=>set(now.season+1,1)]),row(['−',()=>set(now.season,now.episode-1)],b,['+',()=>set(now.season,now.episode+1)]),row(['Done',shut]),
  words('Cove marks this in My List when you close the page.')])
}
function address(){if(open){open=null;sheet.hidden=true;cove('panel',0)}field.focus();field.select()}
/** A press on a controller: 19 up, 20 down, 21 left, 22 right, 23 select, 4 back. */
let padAt=0,padSony=false;
let padBar=false,selected='menu';
function navigateBar(on){
 padBar=on;
 document.body.classList.toggle('padBar',on);
 if(on){clearTimeout(tuckTimer);$(selected).focus()}
 else restBar()
}
function barKey(k){
 if(k===4||k===20){navigateBar(false);cove('leaveBar');return}
 const list=[...bar.querySelectorAll('button,input')].filter(b=>!b.disabled&&b.offsetWidth);
 let at=list.findIndex(b=>b.id===selected);
 if(k===21||k===22)at=(at+(k===21?-1:1)+list.length)%list.length;
 const b=list[at]||$('menu');
 selected=b.id;b.focus();
 if(k===23){
  if(b===field)typeIn(field);
  else b.click()
 }
}
const byPad=()=>document.body.classList.contains('pad');
// Called when a pointer really moves. A page also hears of a move when a question opens under a resting mouse.
function byPointer(){document.body.classList.remove('pad')}
function key(k,sony=padSony){
 padAt=Date.now();padSony=sony;document.body.classList.add('pad');
 if(open&&steer){steer(k);return}
 if(asking&&k===4){askDone();return}
 if(padBar&&!open&&!asking){barKey(k);return}
 if(k===4){shut();return}
 askWait();
 const all=[...(asking?card:sheet).querySelectorAll('button,input,textarea')].filter(b=>!b.disabled),at=document.activeElement;
 if(at.by){askStep(at,k);return}
 if(k===23){if(at.matches('button,[type=checkbox]'))at.click();else if(at.matches(LINES))typeIn(at);return}
 if(!all.includes(at)){all[0]?.focus();return}
 const r=at.getBoundingClientRect(),x=r.left+r.width/2,y=r.top+r.height/2;
 let best=null,least=Infinity;
 for(const el of all){
  if(el===at)continue;
  const q=el.getBoundingClientRect(),dx=q.left+q.width/2-x,dy=q.top+q.height/2-y,along=k===19?-dy:k===20?dy:k===21?-dx:dx,across=k<21?Math.abs(dx):Math.abs(dy);
  if(along<8||k>20&&across>r.height)continue;
  const far=along+across*(k<21?.35:2);
  if(far<least){least=far;best=el}
 }
 best?.focus();best?.scrollIntoView({block:'nearest'})
}
/** The season or episode number in a question. */
function askStep(i,k){
 if(k===19||k===20)i.by(k===19?1:-1);
 else if(k===21)i.back?.().focus();
 else i.next().focus()
}
$('back').onclick=()=>{shut();cove('back')};$('forward').onclick=()=>{shut();cove('forward')};$('reload').onclick=()=>{shut();cove('reload')};$('home').onclick=()=>{shut();cove('home')};
$('updates').onclick=()=>{shut();cove('update')};$('tile').onclick=pin;$('source').onclick=()=>{shut();cove('source')};$('power').onclick=()=>cove('exit');
$('full').onclick=()=>{shut();cove('full')};$('menu').onclick=menu;$('clock').onclick=()=>open?shut():episode();$('shield').onclick=()=>open?shut():blocker();
$('form').onsubmit=e=>{e.preventDefault();const v=field.value;if(open)shut();cove('go',v)};
field.onfocus=()=>field.select();field.onblur=()=>{field.value=now.edit||''};
addEventListener('keydown',e=>{
 const k={ArrowUp:19,ArrowDown:20,ArrowLeft:21,ArrowRight:22}[e.key];
 if(e.key==='Escape'){e.preventDefault();if(asking){askDone();return}if(!shut()){if(padBar){barKey(4);return}field.value=now.edit||'';cove('leave')}}
 else if(k&&(open||asking)&&!e.target.matches('input,textarea')){e.preventDefault();key(k)}
});
let width=innerWidth;
addEventListener('resize',()=>{if(innerWidth!==width){width=innerWidth;fit()}});
about=cove('ready');

// A controller types with Cove's own keyboard. While it is open, it is all that this page shows.
function typeIn(i,sony=padSony){
 if(Keys.on)return;
 padSony=sony;
 const submits=i===field||i.matches('input:not([type=number])'),back=()=>{cove('keys',0,false);i.focus()};
 const height=Keys.open({label:i.ariaLabel||i.placeholder,value:i.value,kind:i.type,cap:i.maxLength>0?i.maxLength:0,sony,enter:i===field?'Go':submits?'Enter':'Done',
  done:v=>{
   if(i===field){leaveKeys();if(v.trim()){if(open)shut();cove('go',v)}return}
   i.value=v;back();i.dispatchEvent(new Event('input',{bubbles:true}));
   if(submits)i.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true}))
  },
  cancel:()=>i===field?leaveKeys():back()});
 cove('keys',height,false)
}
function leaveKeys(){cove('keys',0,false);field.blur();if(padBar){navigateBar(false);cove('leaveBar')}else if(overlayMode)cove('tuck');else cove('leave')}
/** A web page's field. Its keys go there. */
function pageKeys(f){
 if(Keys.on||asking||open)return;
 cove('keys',Keys.open({...f,page:true,enter:f.kind==='area'?'New line':f.kind==='search'?'Search':'Enter',send:m=>cove('type',m),done:()=>cove('keys',0,false),cancel:()=>cove('keys',0,false)}),true)
}
/** After a controller's press here, or when it opened a question with a line to fill in. */
function padField(sony){const f=document.activeElement;if(document.hasFocus()&&f.matches(LINES))typeIn(f,sony)}
function padLine(){if(Date.now()-padAt<1500&&document.activeElement.matches(LINES))typeIn(document.activeElement)}

// In fullscreen the controls occupy a small top-center button until opened.
let tuckTimer=0,overlayShown=false;
function restBar(delay=7000){
 clearTimeout(tuckTimer);tuckTimer=0;
 // The hidden bar must never start a timer or pull focus away from a playing video.
 if(overlayMode&&overlayShown&&!open&&!padBar&&!asking&&!Keys.on)tuckTimer=setTimeout(()=>{
  tuckTimer=0;
  if(overlayShown&&!padBar&&!open&&overlayMode&&!asking&&!Keys.on&&!(document.hasFocus()&&document.activeElement===field))cove('tuck')
 },delay)
}
function setOverlay(full,shown){
 overlayShown=shown;
 if(overlayMode!==full){overlayMode=full;if(padBar)navigateBar(false);clock()}
 restBar()
}
addEventListener('pointermove',()=>restBar());
addEventListener('pointerdown',()=>restBar());
field.addEventListener('blur',()=>restBar());
addEventListener('blur',()=>restBar());
