'use strict';
// Every question about what is playing, as on TVs. Playback is paused while one is open and goes on when it closes.
const card=$('card'),WAIT=3000,LENGTH=10000;
let ring=null,ringAt=0,ringTimer=0;
const code=(s,n)=>'S'+s+' E'+n,listed=()=>'My List has '+code(asking.season,asking.episode)+'.';
function askOff(){ringStop();asking=null;card.hidden=true;card.replaceChildren();document.body.classList.remove('asking')}
function askDone(){askOff();cove('askDone')}
function ringStop(){clearInterval(ringTimer);ringAt=0;if(ring)ring.hidden=true}
// Also called on input, so the ring never finishes while someone is choosing.
function ringStart(){
 ringStop();ringAt=Date.now()+WAIT;
 ringTimer=setInterval(()=>{
  const at=Date.now()-ringAt;if(at<0)return;
  // Another window is in front. Wait again when this one returns.
  if(!cove('front')){ringStart();return}
  if(at>=LENGTH){const yes=ring.previousSibling;ringStop();yes.click();return}
  ring.hidden=false;ring.style.setProperty('--part',at/LENGTH*100+'%');ring.textContent=Math.ceil((LENGTH-at)/1000)
 },100)
}
const askWait=()=>{if(ringAt)ringStart()};
/** Shows a question, or the next one in its place. Every part is an element. */
function question(title,text,why,parts){
 ringStop();ring=null;
 const make=(tag,words,kind)=>{const e=document.createElement(tag);e.textContent=words;e.className=kind||'';return e};
 card.replaceChildren(make('div','COVE   /   PLAYBACK PAUSED','badge'),make('h2',title));
 if(text)card.append(make('p',text));
 if(why)card.append(make('div',why.text,'why l'+why.level));
 card.append(...parts);
 document.body.classList.add('asking');card.hidden=false;card.style.width=asking.width+'px';card.setAttribute('aria-label',title);
 card.style.maxHeight='none';const height=card.offsetHeight;card.style.maxHeight='';
 cove('askSize',height);
 const steps=byPad()&&card.querySelector('.step input');
 (steps||card.querySelector('[data-first]')||card.querySelector('button,input'))?.focus();if(!steps)padLine()
}
function press(words,act,first){const b=document.createElement('button');b.textContent=words;b.onclick=act;if(first)b.dataset.first='';return b}
function pair(...all){const d=document.createElement('div');d.className='pair';d.append(...all.filter(Boolean));return d}
// The less common answers share one row.
const others=()=>pair(press('Choose another episode',()=>askPick('Which episode is playing?','',null,asking.counts,asking.season,asking.episode,askSave)),asking.enabled&&press('Something else is playing',askOther));
const askSave=(s,n)=>{cove('askSave',s,n);askDone()};
function ask(q){
 if(open)shut();
 asking=q;
 document.body.classList.toggle('pad',!!q.pad);if(q.pad)padSony=!!q.sony;
 if(q.kind==='next')askNext();
 else if(q.kind==='match')question('Are you watching '+code(q.s,q.n)+'?',q.show+(q.title?'  ·  '+q.title:'')+'\n'+listed(),q.why,
  [press('Yes, '+code(q.s,q.n),()=>askSave(q.s,q.n),true),press('No, still '+code(q.season,q.episode),()=>{cove('askQuiet');askDone()}),others()]);
 else if(q.kind==='still')askStill();
 else askShow(q.why)
}
/** Playback moved on. This is the only question that can answer itself. */
function askNext(){
 const q=asking,row=document.createElement('div'),auto=document.createElement('label'),box=document.createElement('input');
 row.className='yes';ring=document.createElement('div');
 const circle=ring;circle.className='ring';circle.hidden=true;
 row.append(press('Yes, next episode',()=>{cove('askNext');askDone()},true),circle);
 box.type='checkbox';box.checked=q.auto;auto.append(box,'Autoplay the next episode');
 box.onchange=()=>{cove('askAuto',box.checked);box.checked?ringStart():ringStop()};
 question('Did the next episode start?',q.season<1?q.show||'Playback moved on.':listed()+(q.code?' This looks like '+q.code+'.':''),q.why,
  [row,press('No, same episode',()=>{cove('askSame');askDone()}),others(),auto]);
 ring=circle;if(q.auto)ringStart()
}
/** Nothing on the page names this show. A row is given when the page names another My List title. */
function askStill(){
 const q=asking,other=q.shelf[q.row];
 question('Still watching '+q.show+'?',listed(),q.why,[other&&press('No, '+other.name,()=>askHave(other),true),
  press('Yes, '+q.show,()=>{cove('askQuiet');cove('askKnown');if(q.placed)askDone();else askShow(null)},!other),
  press(other?'Something else':'No, something else',askOther)].filter(Boolean))
}
/** This show is playing, but its episode was never chosen for this source. */
const askShow=why=>askPick('Which episode of '+asking.show+'?','Asked once for this source.',why,asking.counts,asking.season,asking.episode,askSave);
function askOther(){
 question('What are you watching?','Cove keeps '+asking.show+' at '+code(asking.season,asking.episode)+'.',null,
  [press('A new show to add',askAdd,true),asking.shelf.length&&press('A title already in My List',askShelf),press('Don’t add it',()=>{cove('askIgnore');askDone()})].filter(Boolean))
}
function askShelf(){
 const d=document.createElement('div');d.className='rows';
 d.append(...asking.shelf.map(t=>press(t.name+(t.s>0?'':'   ·   Movie'),()=>askHave(t))));
 question('Choose from My List','Cove will follow this title instead.',null,[d])
}
function askHave(t){
 const done=(s,n)=>{cove('askInstead','have',t.id,t.name,t.counts,s,n);askDone()};
 if(!t.s)done(0,0);else askPick('Which episode of '+t.name+'?','',null,t.counts,t.s,Math.max(1,t.n),done)
}
function askAdd(){
 const i=document.createElement('input');i.maxLength=100;i.placeholder='Show name';i.value=asking.suggestion;i.spellcheck=false;
 const go=()=>{
  const name=i.value.trim();if(name.length<2){i.focus();return}
  askPick('Which episode of '+name+'?','',null,{},1,1,(s,n)=>{cove('askInstead','new','',name,{},s,n);askDone();say('Go back to Cove to add '+name)})
 };
 i.onkeydown=e=>{if(e.key==='Enter')go()};
 question('What is the show called?','Cove finds it when you go back to My List.',null,[i,press('Next',go)]);i.select()
}
function askPick(title,text,why,counts,s,n,done){
 const known=counts&&typeof counts==='object'?counts:{},last=Math.max(0,...Object.keys(known).map(Number)),most=()=>last?Number(known[S.value])||0:9999;
 const field=(name,value,max)=>{
  const d=document.createElement('div'),b=document.createElement('b'),i=document.createElement('input');
  d.className='step';b.textContent=name;i.type='number';i.min=1;i.value=Math.max(1,value);i.ariaLabel=name;
  const by=x=>{i.value=Math.min(max()||1,Math.max(1,Number(i.value)+x));if(i===S)N.value=Math.min(N.value,most()||1)};
  d.append(b,press('−',()=>by(-1)),i,press('+',()=>by(1)));d.input=i;d.by=by;return d
 };
 let S,N;
 const season=field('Season',s,()=>last||999);S=season.input;
 const episode=field('Episode',n,most);N=episode.input;
 const save=()=>{
  const x=Number(S.value),y=Number(N.value);
  if(!(x>=1&&y>=1&&x<=999&&y<=9999&&Number.isInteger(x)&&Number.isInteger(y))||last&&y>most()){card.querySelector('h2').textContent='Choose an available season and episode';return}
  done(x,y)
 };
 for(const i of [S,N])i.onkeydown=e=>{if(e.key==='Enter')save()};
 // As on TVs, for a controller: up and down change the number, and A goes on to the next field.
 S.next=()=>N;N.next=()=>card.querySelector('[data-first]');N.back=()=>S;
 S.by=x=>season.by(x);N.by=x=>episode.by(x);
 if(byPad())text+=(text?' ':'')+'Up and down to change, '+(padSony?'Cross':'A')+' for the next field.';
 question(title,text,why,[season,episode,press('Save and resume',save,true)])
}
for(const type of ['keydown','pointerdown','pointermove'])card.addEventListener(type,askWait);
