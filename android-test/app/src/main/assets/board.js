const sports={
 'basketball/nba':'NBA','football/nfl':'NFL','hockey/nhl':'NHL',
 'football/college-football':'NCAA football','basketball/mens-college-basketball':'NCAA men’s basketball','basketball/womens-college-basketball':'NCAA women’s basketball',
 'mma/ufc':'UFC','mma/pfl':'PFL','baseball/mlb':'MLB','basketball/wnba':'WNBA'
};
const hour=3600000, loaded=native&&Cove.board?JSON.parse(Cove.board()):{};
let board=Object.assign({on:[false,false],auto:true,follows:[],cache:{}},loaded),livePage=!native,studio=null,stack=[],banner=-1,slide=[0,0],ticker=0,rotation=0,job=0,requests=new Map();
board.movies=board.movies||{};board.spans=board.spans||{};board.series=board.series||[];
board.follows=board.follows.filter(f=>!f.key.startsWith('es:'));
for(const key of Object.keys(board.cache))if(key.startsWith('es:')||/^film:(movies|recent|premieres)$/.test(key)||/:(day|game)\d+$|^verify:/.test(key)&&Date.now()-board.cache[key].at>120*hour)delete board.cache[key];
const titleOf=l=>sports[l]||soccer[l.slice(7)]||l;
const feedKey=l=>l+':events';
// Building a date formatter is slow, so each one is kept until Home is shown again.
const formatters=new Map();
function dateText(t,options){
 const key=JSON.stringify(options);
 if(!formatters.has(key))formatters.set(key,new Intl.DateTimeFormat('en-US',options));
 return formatters.get(key).format(t)
}
const today=t=>new Date(t).toLocaleDateString('en-GB',{timeZone:'America/New_York',year:'numeric',month:'2-digit',day:'2-digit'}).split('/').reverse().join('');
const when=(t,tba)=>dateText(t,tba?{weekday:'short',month:'short',day:'numeric'}:{weekday:'short',month:'short',day:'numeric',hour:'numeric',minute:'2-digit'})+(tba?' · Time TBA':'');
const norm=s=>String(s||'').normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase().replace(/[^a-z0-9]+/g,' ').trim();
const cacheSizes=new WeakMap();
function cacheSize(entry){
 if(!cacheSizes.has(entry))cacheSizes.set(entry,JSON.stringify(entry).length);
 return cacheSizes.get(entry)
}
// Downloads arrive in bursts. Write them together once the remote is quiet, or when Home is hidden.
let saveTimer=0,saveDue=0;
function saveFeeds(delay){
 const due=Date.now()+delay;
 if(saveTimer&&saveDue<=due)return;
 clearTimeout(saveTimer);saveDue=due;
 saveTimer=setTimeout(()=>{saveTimer=0;const left=quietIn(1500);if(left)saveFeeds(left);else writeBoard()},delay)
}
// A settings change. The kept card lists no longer apply.
function storeBoard(){lists=[null,null];writeBoard()}
function writeBoard(){
 clearTimeout(saveTimer);saveTimer=0;
 const entries=Object.keys(board.cache).sort((a,b)=>board.cache[b].at-board.cache[a].at);
 let size=0;for(const k of entries){size+=cacheSize(board.cache[k]);if(size>850000)delete board.cache[k]}
 if(native&&Cove.saveBoard){
  // A feed can complete while the user is still previewing banner edits.
  const draft=editor?.kind==='banners'?JSON.parse(editor.before):null;
  Cove.saveBoard(JSON.stringify(draft?{...board,on:draft.on,design:draft.design}:board))
 }
}
function available(e,now){return !e.done&&daysOut(e.t,now)<=span('sports')&&e.t>now-(e.tba?12:4)*hour}
function parseFeed(key,text){
 if(key.startsWith('film:'))return filmParse(key,text);
 if(key.startsWith('verify:'))return parseMatch(text);
 const [league,mode]=key.split(':'),json=JSON.parse(text);
 if(mode==='teams')return {teams:json.sports[0].leagues[0].teams.map(({team:t})=>[t.id,t.displayName,t.abbreviation,t.color]).sort((a,b)=>a[1].localeCompare(b[1]))};
 let events=[],record=json.team&&json.team.recordSummary||'',mma=league.startsWith('mma/');
 for(const e of mode.startsWith('game')?[json]:json.events){
  const c=e.competitions[0],st=(mma?e.status:null)||c.status||e.status||{},type=st.type||{};
  const sides=c.competitors||[],score=sides.map(s=>typeof s.score==='object'&&s.score?s.score.displayValue:s.score);
  let done=type.completed||type.state==='post'||/cancel|postpon/i.test(type.name||''),running=type.state==='in'&&!done;
  let name=(e.name||e.shortName||'').replace(/\b(\w+) \1\b/,'$1');
  const records=sides.map(s=>s.records?.[0]?.summary).filter(Boolean);
  const matchup=records.length===2?records.join(' / '):'';
  if(!mma&&sides.length===2&&score.every(s=>s!=null)&&(done||running))name=sides.map((s,i)=>(s.team.abbreviation||s.team.displayName)+' '+score[i]).join('   •   ');
  const detail=running?([type.shortDetail||type.detail,st.displayClock&&st.displayClock!=='0:00'&&!(type.shortDetail||type.detail||'').includes(st.displayClock)?st.displayClock:''].filter(Boolean).join(' · ')||'In progress'):done?type.description:'';
  let t=Date.parse(e.date);
  // An undecided start is sent as midnight Eastern, which is the previous day farther west.
  if(e.timeValid===false&&new Date(t).toLocaleString('en-US',{timeZone:'America/New_York',hour:'numeric',hourCycle:'h23'})==='00')t+=12*hour;
  const teams=['home','away'].map(at=>sides.find(s=>s.homeAway===at)?.team).filter(Boolean).map(x=>/college/.test(league)?x.shortDisplayName:x.displayName);
  const vs=mma?(name.match(/^UFC \d+/)||[''])[0]:teams.length===2?teams.join(' vs '):'';
  if(t&&name)events.push({vs,...badgeInfo(league,json,sides,score,running,done),id:e.id,t,name,short:e.shortName,detail,done:!!done,running,stage:matchup,tba:e.timeValid===false});
 }
 return {events,record,hasMarks:true};
}
let failures={};
function getFeed(key,ttl,home=false){
 let cached=board.cache[key],now=Date.now();
 if(key.startsWith('film:')&&!requests.has(key)&&Array.from(requests.keys()).some(k=>k.startsWith('film:')))return cached;
 if(!livePage||!native||!Cove.scores||!navigator.onLine||requests.has(key)||failures[key]>now||(cached&&now-cached.at>=0&&now-cached.at<ttl))return cached;
 const wide=key.startsWith('mma/')&&span('sports')>45,ask=wide?key+span('sports'):key;
 const ticket=++job;requests.set(key,{ticket,text:[],home,started:now,ttl});if(home&&banner===0&&Cove.bannerScores)Cove.bannerScores(ask,ticket);else if(home&&Cove.homeScores)Cove.homeScores(ask,ticket);else Cove.scores(ask,ticket);return cached;
}
// Soccer schedules list only future fixtures, so hold on to games that just left them.
function keepRecent(key,data){
 const old=board.cache[key]?.events,now=Date.now();
 if(!old||!data.events||!/:\d+$/.test(key))return data;
 const ids=new Set(data.events.map(e=>e.id));
 return {...data,events:data.events.concat(old.filter(e=>!ids.has(e.id)&&e.t<now&&e.t>now-72*hour))}
}
function boardData(ticket,part,last){
 let key,r;for(const [id,request] of requests){if(request.ticket===ticket){key=id;r=request;break}}
 if(!r)return;if(r.home&&!scoresAllowed()){requests.delete(key);return}r.text.push(part);if(!last)return;requests.delete(key);
 try{const data=parseFeed(key,r.text.join(''));board.cache[key]={...keepRecent(key,data),at:r.started||Date.now()};delete failures[key];saveFeeds(key.includes(':game')?120000:3000)}
 catch(e){failures[key]=Date.now()+((r.ttl===intervalMs||r.ttl===focusedMs)?r.ttl:600000)}
 if(studio&&studio.pending===key)drawStudio();
 if(!studio&&tab===0)refreshBoard(key.startsWith('film:')?2:1);
}
function boardState(visible){
 clockVisible=visible;clock();skyVisibility(visible);
 livePage=visible;if(!visible)waitingMarks.clear();sportInput();myList.visible(visible);if(visible)formatters.clear();else{requests.clear();posterTicket++;pendingArt="";if(saveTimer)writeBoard()}
 if(visible&&studio)drawStudio();
 scheduleBoard();
}
function scheduleBoard(){
 clearInterval(ticker);clearInterval(rotation);clearTimeout(sportTimer);cancelScores();idleFrom=Date.now();
 if(!livePage||studio||tab!==0||!board.on.some(Boolean))return;
 // Show the kept cards at once, then bring them up to date.
 if(lists.some(Boolean)){drawRibbons(0);refreshBoard(3)}else drawRibbons();
 const periods=board.design.map((s,i)=>board.on[i]?speeds[s.speed]*1000:0);
 const due=periods.map(ms=>ms?Date.now()+ms:Infinity);
 function run(){
  const now=Date.now();let redraw=false;
  due.forEach((at,i)=>{if(at<=now){due[i]=now+periods[i];if(banner<0&&!menu&&!move&&counts[i]>1){slide[i]++;redraw=true}}});
  if(redraw)drawRibbons(0);
  const delay=Math.min(...due)-now;if(isFinite(delay))rotation=setTimeout(run,Math.max(1,delay))
 }
 run();
 ticker=setInterval(()=>{if(!menu)refreshBoard(3)},60000)
}
function matches(f,e){
 if(f.event)return e.id===f.event;
 return true;
}
// A season schedule is large, so check it often only when a game is near.
function scheduleTtl(f,cached,now){
 const near=cached?.events?.some(e=>!e.done&&e.t>now-12*hour&&e.t<now+36*hour);
 return near?(f.team?12:4)*hour:(f.team?36:12)*hour
}
const dotted=text=>text?'  ·  '+text:'';
function secondScore(f,e,ttl){
 const key=matchKey(e),data=key&&scoreFeed(key,ttl),game=data&&backupScore(f.league,e,data.game);
 return game?{game,at:data.at}:null
}
function cards(which,now){
 let top=[],later=[],finished=[],seen=new Set();
 if(which)return entertainment(now);
 const picks=board.follows,ahead=span('sports'),keep=span('finals')*hour;
 for(const f of picks){
  const cached=board.cache[f.key];
  const legacy=cached?.events?.some(e=>!e.done&&!('pair' in e)&&!('brand' in e)&&e.t>now);
  const data=scoreFeed(f.key,legacy&&!cached.hasMarks?0:scheduleTtl(f,cached,now));
  let found=0;
  if(data&&data.events){
   const sorted=data.events.filter(e=>matches(f,e)).sort((a,b)=>a.t-b.t);
   for(let e of sorted){
    if(daysOut(e.t,now)>ahead||e.t<=now-Math.max(12*hour,keep))continue;
    const key=f.league.startsWith('mma/')?f.key:f.league+':game'+e.id;
    const prev=board.cache[key],before=prev&&prev.events.find(x=>x.id===e.id);
    const overtime=before?.running&&!before.done&&now-prev.at<5*60000;
    if(!e.tba&&now-e.t>=Math.max(4*hour,keep)&&!overtime)continue;
    let updated=data.at;
    // An older game stays only once its final score is known.
    if(!e.tba&&now-e.t>=4*hour&&!overtime&&!e.done){
     const past=before?.done?prev:scoreFeed(key,3*hour),final=past?.events.find(x=>x.id===e.id);
     const other=final?.done?null:failures[key]&&secondScore(f,e,3*hour);
     if(!final?.done&&!other?.game.done)continue;
     e=final?.done?final:other.game;updated=final?.done?past.at:other.at
    }
    const windowOpen=now>=e.t&&(now-e.t<4*hour||overtime)&&!e.done&&!e.tba;
    if(e.t>now)nextPoll=Math.min(nextPoll,e.t);
    if(windowOpen){
     const fresh=before&&before.done?prev:scoreFeed(key,liveInterval());
     const game=fresh&&fresh.events.find(x=>x.id===e.id);
     if(game){e=game;updated=fresh.at}
     if(failures[key]&&now-updated>5*60000){
      const other=secondScore(f,e,10*60000);
      if(other){e=other.game;updated=other.at}
     }
    }
    if(seen.has(f.league+e.id)){found++;continue}
    
    let live=windowOpen&&e.running&&!e.done,stale=live&&now-updated>5*60000;
    const tag=titleOf(f.league),record=data.record?(board.on.every(Boolean)?(clubs[f.league]?.find(row=>row[0]===f.team)?.[2]||'Record'):f.name)+'  '+data.record:'';
    let detail=e.done?(e.detail||'Final'):live?(e.detail||'In progress'):when(e.t,e.tba);
    // Check only the next game, and only once its date is close.
    if(!found&&e.t>now&&e.t<now+48*hour&&matchKey(e))detail+=dotted(matchLabel(f.league,e,scoreFeed(matchKey(e),24*hour)?.game));
    if(stale)detail+=' · As of '+new Date(updated).toLocaleTimeString('en-US',{hour:'numeric',minute:'2-digit'});
    const line={pair:e.pair,brand:e.brand,pick:f,tag:(live&&!stale?'● LIVE  ·  ':'')+tag,name:e.name,short:e.short,info:[detail,record||e.stage].filter(Boolean).join('   ·   '),t:e.t};
    if(e.done&&!keep){seen.add(f.league+e.id);continue}
    if(e.done)finished.push(line);else{(live||!found?top:later).push({...line,live});found++}
    seen.add(f.league+e.id);
   }
  }
  if(!found&&!(f.event&&data?.events.some(e=>e.id===f.event&&daysOut(e.t,now)>ahead))&&!finished.some(c=>c.pick===f))later.push({tag:titleOf(f.league),name:f.name,info:[data&&data.record,requests.has(f.key)?'Checking schedule…':failures[f.key]||!navigator.onLine?'Schedule offline':f.event?'Event finished or unavailable':'No games within '+spanText('sports')].filter(Boolean).join('  ·  ')});
 }
 top.sort((a,b)=>Number(b.live)-Number(a.live)||a.t-b.t);
 const all=top.concat(later,finished);
 return all.length?all:[{tag:'Sports',name:picks.length?'No games within '+spanText('sports'):'Choose your favorites',info:'Personalize to follow teams and events'}]
}
let counts=[1,1];
// The current cards of each banner. Browsing only steps through them.
let lists=[null,null],boardTimer=0,boardStale=0;
function quietIn(ms){return Math.max(0,Math.ceil(lastInput+ms-performance.now()))}
// Rebuild the lists between presses. 1 is sports, 2 is Movies & TV.
function refreshBoard(stale){
 boardStale|=stale;
 if(!boardTimer)boardTimer=setTimeout(()=>{
  boardTimer=0;
  if(quietIn(450)){refreshBoard(0);return}
  const due=boardStale;boardStale=0;
  if(tab===0&&livePage&&!studio)drawRibbons(due)
 },quietIn(450))
}
// Left and right scroll a banner only after OK selects it, like Continue watching.
let bannerBrowsing=false;
function focusBanner(i){
 banner=i;bannerBrowsing=false;
 // Scores follow shortly after sports takes focus.
 if(i===0)nextPoll=Math.min(nextPoll,Date.now()+500);else sportInput();
 drawRibbons(0)
}
function drawRibbons(stale=3){
 const root=$('#ribbons');
 document.body.classList.toggle('withboard',tab===0&&board.on.some(Boolean));
 document.body.classList.toggle('focusBanner',banner>=0);
 if(tab!==0||!livePage||studio){root.textContent="";return}
 if(stale&1||!lists[0])nextPoll=Infinity;
 const both=board.on.every(Boolean);
 board.on.forEach((on,i)=>{
  let node=root.querySelector(i?'.cinema':'.ribbon:not(.cinema)');
  if(!on){node?.remove();return}
  if(!node){
   node=el(root,'ribbon'+(i?' cinema':''));
   if(!i&&node!==root.firstChild)root.prepend(node);
   node.onclick=()=>{if(banner!==i)focusBanner(i);bannerKey(23)};
   node.oncontextmenu=e=>{e.preventDefault();banner=i;openStudio(i)};
   for(const tag of ['em','b','small'])node.appendChild(document.createElement(tag))
  }
  const browsing=banner===i&&bannerBrowsing;
  node.classList.toggle('focus',banner===i);node.classList.toggle('browsing',browsing);
  const list=stale>>i&1||!lists[i]?lists[i]=cards(i,Date.now()):lists[i];counts[i]=list.length;
  if(i&&banner===1&&activeFilm?.id&&!scrollingFilm){const held=list.findIndex(x=>x.id===activeFilm.id);if(held>=0)slide[i]=held}
  const n=slide[i]%list.length,card=list[n];
  ribbonStyle(node,i);
  if(i){
   activeFilm=card;
   const src=board.design[i].art&&card.image||'';
   if(node.posterSrc!==src||src&&!node.querySelector('.poster')&&badPosters.get(src)<=Date.now()){
    node.posterSrc=src;
    node.querySelector('.poster')?.remove();
    if(src){
     const img=document.createElement('img');img.className='poster';img.alt='';
     node.prepend(img);showPoster()
    }
   }
   node.classList.toggle('playable',!!card.video)
  }
  const club=card.pick&&clubs[card.pick.league]?.find(r=>r[0]===card.pick.team);
  if(club&&/^[a-f0-9]{6}$/i.test(club[3]))node.style.setProperty('--club','#'+club[3]);
  else node.style.removeProperty('--club');
  node.classList.toggle('playing',!!card.live);
  for(const [tag,txt] of [['em',card.tag+(browsing?'     ‹  '+(n+1)+' / '+list.length+'  ›':board.design[i].count?'     '+(n+1)+' / '+list.length:'')],['b',both&&card.short&&!card.tag.includes('LIVE')?card.short:card.name],['small',card.info]]){
   const v=node.querySelector(tag);
   if(!i&&tag==='b'){
    // Clock and score ticks keep decoded team marks mounted.
    const key=JSON.stringify([both,card.brand,card.pair?.map(x=>[x.logo,x.long,x.abbr,!!x.points]),card.pair?.some(x=>x.logo)?null:txt]);
    if(key!==v.matchKey){v.matchKey=key;v.className='';v.textContent=txt;sportsTitle(v,card,both)}
    else if(card.pair)v.querySelectorAll('.points').forEach((el,j)=>{if(el.textContent!==card.pair[j].points)el.textContent=card.pair[j].points})
   }else if(v.textContent!==txt)v.textContent=txt
  }
  if(node.title!==card.name)node.title=card.name;
 });
 planScores();
 if(banner>=0){
  bannerHints();
  const list=root.children[banner===1&&both?1:0];if(list)$('#selection').textContent=list.title;
 }
}
function bannerHints(){
 const both=board.on.every(Boolean);
  hintFor($('#hint'),!bannerBrowsing?'OK to browse   ·   Hold OK to personalize':
   '←  →   Browse   ·   '+(banner===1&&activeFilm?.video?'OK  Watch trailer':'OK to finish')+'   ·   Hold OK to personalize');
  hintFor($('#hint2'),both&&!bannerBrowsing?(banner?'←  Sports':'→  Movies & TV'):'↓  Return to apps');
}
let scrollingFilm=false;
function advanceSlide(d){scrollingFilm=true;slide[banner]=(slide[banner]+counts[banner]+d)%counts[banner];drawRibbons(0);scrollingFilm=false}
function bannerKey(k){
 if(k===23){
  if(bannerBrowsing&&banner===1&&activeFilm?.video){if(native&&Cove.trailer)Cove.trailer(activeFilm.video);return}
  bannerBrowsing=!bannerBrowsing;drawRibbons(0)
 }
 else if((k===21||k===22)&&bannerBrowsing)advanceSlide(k===21?-1:1);
 else if(k===21||k===22){const next=k===22?1:0;if(next!==banner&&board.on[next])focusBanner(next)}
 else if(k===4&&bannerBrowsing){bannerBrowsing=false;drawRibbons(0)}
 else if(k===82)openStudio(banner);
 else if(k===4||k===20){banner=-1;bannerBrowsing=false;sportInput();lastSide=null;render(true);drawRibbons(0)}
}
const badge=s=>s.split(/\s+/).map(t=>t[0]).join('').slice(0,3).toUpperCase();
function followID(f){return [f.league,f.team||f.event||'*'].join(':')}
function chosen(f){return board.follows.some(x=>followID(x)===followID(f))}
function togglePick(f){
 const exists=chosen(f),i=0;
 if(exists)board.follows=board.follows.filter(x=>followID(x)!==followID(f));
 else{board.follows.push(f);board.on[i]=true}
 slide[i]=0;storeBoard();toast((exists?'Removed  ·  ':'Following  ·  ')+f.name);drawStudio()
}
function openStudio(i){
 stack=[];banner=-1;studio={screen:'root',i,cursor:0,q:''};scheduleBoard();drawStudio()
}
function pushScreen(screen,l){
 stack.push(studio);studio={screen,l,i:studio.i,cursor:0,q:''};drawStudio()
}
function popScreen(){
 if(stack.length){studio=stack.pop();drawStudio();return}
 studio=null;$('#studio').textContent='';lastSide=null;render();scheduleBoard()
}
function boardSearch(q){if(studio?.screen==='series'){
 const name=q.trim().slice(0,75);if(name&&!board.series.includes(name)){board.series.push(name);storeBoard()}drawStudio();return
}if(studio){studio.q=q;studio.cursor=0;drawStudio()}}
let picks=[];
function drawStudio(){
 if(studio.screen==="custom")return;
 const s=studio,i=s.i,l=s.l,root=$('#studio');root.textContent='';picks=[];s.pending='';
 const follows=board.follows,sport=i?'Movies & TV':'Sports';
 let heading=sport+' banner',sub='Choose leagues, teams and events. Your changes save automatically.';
 const add=(name,desc,icon,fn,checked=false,color='',star=false)=>picks.push({name,desc,icon,fn,checked,color,star});
 const pick=(f,desc,code,color)=>add(f.name,desc,code,()=>togglePick(f),chosen(f),color,true);
 const league=(id,icon)=>{const n=follows.filter(f=>f.league===id).length;add(titleOf(id),n?n+' following':id.startsWith('mma/')?'Fight cards & events':'Teams & games',icon,()=>pushScreen('league',id),n>0)};
 const search=()=>add(s.q?'Clear search':'Search',s.q||'Type with your TV keyboard','⌕',()=>{if(s.q)boardSearch('');else if(native&&Cove.searchBoard)Cove.searchBoard();else boardSearch(prompt('Search')||'')});
 const filtered=(label)=>!s.q||norm(label).includes(norm(s.q));
 const pending=(key)=>{s.pending=key;return getFeed(key,key.endsWith(':teams')?7*24*hour:4*hour)};
 const empty=(key)=>{const wait=requests.has(key),bad=failures[key]||!navigator.onLine;
 add(wait?'Loading…':bad?'Schedule unavailable':'No fixtures listed',wait?'Checking for updates':bad?'Select to retry':'Try another league or event','↻',()=>{if(!wait&&bad){delete failures[key];drawStudio()}})};
 if(s.screen==='art'){
  heading=s.item.name;sub='Choose a design for this website. Changes apply on Home and Media.';
  for(let n=0;n<48;n++)add(['Ocean','Violet','Berry','Lagoon','Sunset','Indigo','Plum','Sky'][n%8],['Stripes','Orbit','Echo','Slant','Prism','Split'][Math.floor(n/8)],'',()=>{changeSite(s.item,n);popScreen()},s.item.design===n);
 }else if(s.screen==='series'){
  heading='Episode reminders';sub='Add show names to limit episode reminders. Leave this list empty to see all shows.';
  add('Add a show','Enter a title or keyword','TV',()=>{if(native)Cove.addShow();else boardSearch(prompt('Show title')||'')});
  for(const name of board.series)add(name,'Select to remove','TV',()=>{board.series=board.series.filter(q=>q!==name);storeBoard();drawStudio()},true);
  add('Done','Back to Movies & TV','OK',popScreen)
 }else if(s.screen==='root'){
  add(sport+' banner',board.on[i]?'On  ·  Show on Home':'Off  ·  Hidden on Home',board.on[i]?'ON':'OFF',()=>{board.on[i]=!board.on[i];storeBoard();drawStudio()},board.on[i]);
  if(!i)add('Following',follows.length+' saved  ·  Review or remove','★',()=>pushScreen('saved'));
  add('Rotation',durations[board.design[i].speed]+'  ·  Select to change','↻',()=>{const s=board.design[i];s.speed=(s.speed+1)%speeds.length;storeBoard();drawStudio()});
  add('Timeframes',i?'How far ahead or back titles appear':spanLabel('sports'),'◷',()=>pushScreen('times'));
  if(i){
   sub='Choose what appears on Home. Select a trailer to watch it.';
   for(const [key,label] of Object.entries(categories)){
    const on=board.movies[key]!==false;
    add(label,(on?'On':'Off')+'  ·  '+spanLabel(key),badge(label),()=>{
     board.movies[key]=!on;slide[1]=0;activeFilm=null;storeBoard();drawStudio()
    },on)
   }
   add('My List',board.movies.myList===false?'Off':'On  ·  Progress and releases','TV',()=>{
    board.movies.myList=board.movies.myList===false;slide[1]=0;activeFilm=null;storeBoard();drawStudio()
   },board.movies.myList!==false);
   add('Episode reminders',board.series.length?board.series.length+' saved':'All shows  ·  Filter by title','TV',()=>pushScreen('series'));
  }else{
   for(const id of ['basketball/nba','football/nfl','hockey/nhl'])league(id,titleOf(id));
   add('Soccer',Object.keys(soccer).length+' competitions','FC',()=>pushScreen('soccer'));
   add('NCAA','Football & basketball','UNI',()=>pushScreen('college'));
   add('MMA','UFC & PFL fight cards','VS',()=>pushScreen('mma'));
   league('baseball/mlb','MLB');league('basketball/wnba','W');
  }
  add('Done','Return to Cove','✓',popScreen)
 }else if(s.screen==='times'){
  heading='Timeframes';sub=i?'Choose how far ahead or back each kind of title appears. Select to change.':'Choose how far ahead games appear and how long final scores stay. Select to change.';
  const own=Object.keys(spans).filter(key=>!!spans[key].sport===!i),changed=()=>{slide[i]=0;activeFilm=null;storeBoard();drawStudio()};
  for(const key of own)add(spans[key].name,spanLabel(key)+(span(key)===spans[key].std?'  ·  Standard':''),'◷',()=>{stepSpan(key);if(key==='sports')for(const k of Object.keys(board.cache))if(k.startsWith('mma/'))delete board.cache[k];changed()},span(key)!==spans[key].std);
  add('Restore standards','Resets this banner only','↺',()=>{for(const key of own)delete board.spans[key];changed()});
  add('Done','Back to '+sport,'OK',popScreen)
 }else if(s.screen==='saved'){
  heading='Following';sub='Select a favorite to remove it. Back returns to '+sport+'.';
  if(!follows.some(f=>!l||f.league===l))add('Find favorites','Choose a league or competition','＋',popScreen);
  for(const f of follows.filter(f=>!l||f.league===l))pick(f,titleOf(f.league),badge(f.name))
 }else if(s.screen==='soccer'){
  heading='Soccer';sub='Choose a competition to see its clubs. Coverage follows the ESPN directory.';search();
  for(const id of Object.keys(soccer))if(filtered(soccer[id]+' '+id))league('soccer/'+id,id.split('.')[0].toUpperCase().slice(0,3))
 }else if(s.screen==='college'||s.screen==='mma'){
  const mma=s.screen==='mma';heading=mma?'Mixed martial arts':'College sports';sub=mma?'Follow a promotion or choose individual fight cards.':'Select a sport, then search by school or nickname.';
  Object.keys(sports).filter(k=>mma?k.startsWith('mma/'):k.includes('college')).forEach(id=>league(id,mma?titleOf(id):id.startsWith('football')?'FB':'BB'))
 }else{
  heading=titleOf(l);const key=feedKey(l),mma=l.startsWith('mma/');
  if(s.screen==='events'||mma){
   sub='Follow one event or the full listing. Times use your TV’s time zone.';
   add('Follow all events',heading+'  ·  Available schedule','★',()=>togglePick({name:heading,league:l,key}),chosen({league:l}), '',true);
   search();
   const data=pending(key);
   if(data&&data.events.length){
    for(const e of data.events.filter(e=>available(e,Date.now())).sort((a,b)=>a.t-b.t)){
     if(filtered(e.name+' '+e.stage))pick({name:e.name,league:l,key,event:e.id},when(e.t,e.tba),'VS')
    }
   }
   if(picks.length===2&&!s.q)empty(key)
  }else{
   sub='Select teams to follow. A checkmark means they’re saved to your banner.';
   search();add('Events','Current scoreboard','VS',()=>pushScreen('events',l));
   add('Following',follows.filter(f=>f.league===l).length+' in '+heading,'★',()=>pushScreen('saved',l));
   {
    const k=l+':teams',list=clubs[l]||pending(k)?.teams;
    if(!list?.length)empty(k);
    for(const [id,name,abbr,color] of list||[])if(filtered(name+' '+abbr))pick({name,team:id,league:l,key:l+':'+id},heading,(abbr||badge(name)).slice(0,3),color)
   }
  }
 }
 if(s.q&&!i&&picks.length===(s.screen==='league'&&!l.startsWith('mma/')?3:s.screen==='soccer'?1:2))add('No matches','Clear search to try again','↺',()=>boardSearch(''));
 if(s.q)sub='Search results for “'+s.q+'”  ·  Select Clear search to reset.';
 if(!picks.length)add('Back','No entries','‹',popScreen);
 s.cursor=Math.max(0,Math.min(s.cursor,picks.length-1));
 const start=12*Math.floor(s.cursor/12);
 el(root,'eyebrow','COVE   /   PERSONALIZE   /   '+(s.screen==='art'?'Tile design':sport));
 let top=el(root,'top');let h=document.createElement('h1');h.textContent=heading;top.appendChild(h);el(top,'counter',s.screen==='art'?'48 designs':i?'Movies & TV':'★   '+follows.length+' following');
 el(root,'sub',sub);const grid=el(root,'shelf');
 picks.slice(start,start+12).forEach((p,j)=>{
  const n=start+j,node=el(grid,'pick'+(n===s.cursor?' current':'')+(p.checked?' picked':''));
  if(s.screen==='art'){
   const tile=el(node,'tile');websiteArt(tile,{name:p.name,design:n});
  }
  const icon=el(node,'badge',p.icon);if(s.screen==='art')icon.style.display='none';
  icon.style.setProperty('--tone',/^[a-f0-9]{6}$/i.test(p.color)?'#'+p.color:['#7448ee','#257d95','#ac3883','#3852bb','#ba4b35','#426ca4'][n%6]);
  const box=el(node,'details');
  for(const [tag,v] of [['b',p.name],['small',p.desc]]){const z=document.createElement(tag);z.textContent=v;box.appendChild(z)}
  if(p.checked||p.star)el(node,'star',p.checked?'✓':'＋');
  node.pickIndex=n;node.onclick=()=>{s.cursor=n;p.fn()}
 });
 const footer=el(root,'bottom');for(const v of [picks[s.cursor].name+'   ·   '+picks[s.cursor].desc, 'Page '+(1+start/12)+' / '+Math.ceil(picks.length/12)+'    ·    OK select    ·    Back']){let x=document.createElement('span');if(footer.children.length)hintFor(x,v);else x.textContent=v;footer.appendChild(x)}
}
function studioKey(k){
 if(k===4){if(studio.q)boardSearch('');else popScreen();return}
 const n=studio.cursor;if(k===23){picks[n].fn();return}
 if(k===19)studio.cursor=Math.max(0,n-3);
 if(k===20)studio.cursor=Math.min(picks.length-1,n+3);
 if(k===21||k===22)studio.cursor=Math.max(0,Math.min(picks.length-1,n+(k===21?-1:1)));
 if(n!==studio.cursor){
  if(Math.floor(n/12)!==Math.floor(studio.cursor/12))drawStudio();
  else{
   const row=$('#studio .shelf').children;
   row[n%12].classList.remove('current');row[studio.cursor%12].classList.add('current');
   const item=picks[studio.cursor];$('#studio .bottom span').textContent=item.name+'   ·   '+item.desc
  }
 }
}
function websiteArt(node,item){
 if(item.design>=48)return Shortcut.paint(node,item.name,Shortcut.unpack(item.design));
 const n=item.design||0,h=[202,264,334,166,18,230,285,189][n%8],m=Math.floor(n/8)%6;
 node.classList.add('webtile');node.style.background='linear-gradient(145deg,hsl('+h+',80%,54%),hsl('+((h+31)%360)+',80%,23%))';
 node.style.setProperty('--corner',m%2?'50%':'12%');
 node.style.setProperty('--pattern',['repeating-linear-gradient(90deg,#fff1 0 .8vw,transparent .8vw 2vw)','radial-gradient(circle at 24% 35%,#ffffff30 0 17%,transparent 17.4%)','repeating-radial-gradient(circle at 80% 50%,#ffffff20 0 .22vw,transparent .24vw 1.5vw)','repeating-linear-gradient(45deg,#fff1 0 1vw,transparent 1vw 3vw)','conic-gradient(from 60deg at 20% 60%,#fff2,transparent,#fff2)','linear-gradient(135deg,#ffffff24 42%,transparent 42%)'][m]);
 const b=document.createElement('b');b.textContent=['◆','●','▲','✦','⬡','◒'][m];node.appendChild(b);el(node,'label',item.name)
}
function designSite(a){
 stack=[];studio={screen:"custom",q:""};scheduleBoard();studio.key=Shortcut.edit($("#studio"),a.name,a.design||0,n=>{if(n!==null)changeSite(a,n);popScreen()})
}
function changeSite(a,n){
 if(native&&Cove.site)Cove.site(a.id,n);
 const actual=apps.find(x=>x.id===a.id);if(actual)a=actual;
 if(n<0){apps=apps.filter(x=>x!==a);order=order.filter(x=>x!==a.id);fav=fav.filter(x=>x!==a.id);recent=recent.filter(x=>x!==a.id);delete groups[a.id]}
 else {a.design=n;const node=nodes.get(a);if(node)node.remove();nodes.delete(a)}
}
function syncSites(){if(native&&Cove.sites&&JSON.stringify(apps.filter(a=>a.site))!==JSON.stringify(JSON.parse(Cove.sites()).sort((a,b)=>a.name.localeCompare(b.name))))refresh()}
