// Separate store and view state keep the launcher grid and website pins independent.
const myList=(()=>{
 const root=$('#library'),api=window.Cove||{},day=86400000;
 let saved=null,filter='All',mode='browse',hits=[],cursor=0,row=0,button=0,dialog='',choice=0,
     query='',type='movie',loading=false,seq=0,scene=0,online=true,autoTimer,artTimer;
 const reused=new Map(),pending=new Set();
 const callbacks=new Map(),images=new Map(),failed=new Map(),cache=new Map(),retry=new Map();
 let busy='',draft={},actions=[],requestText=null;
 let sorted=null,lastFilter,revision=api.sourceRevision?.();
 let byId, recentCache, libraryChanges=0, resumeCard;
 function invalidateLibrary(){sorted=byId=recentCache=null;libraryChanges++;refreshBoard(2)}
 function store(urgent=false){invalidateLibrary();if(api.saveLibrary)api.saveLibrary(JSON.stringify(saved));if(typeof CoveProfiles!=='undefined')CoveProfiles.touch(saved,urgent)}
 function find(id){if(!byId)byId=new Map(saved.map(t=>[t.id,t]));return byId.get(id)}
 function recency(t){return Math.max(t.activity||0,t.updated||0)}
 const accents={Mint:'#54eea2',Sky:'#70ceff',Gold:'#ffce65',Lilac:'#d3aaff',Rose:'#ff91b8'};
 spectrumNames.forEach((name,i)=>accents[name]=spectrumInk[i]);
 const view=watchSettings.view||(watchSettings.view={sort:'Recent',accent:'Mint',spoilers:'Show',art:'On',home:'All',limit:8});
 if(!view.webDetect)view.webDetect='On';
 let scrollKey='',scrollStart=0,cardActive=false,scrollFrame=0;
 function scrollSummary(){
  const active=row===2&&!side&&!dialog;
  const node=root.querySelector('.heroSummary:not(.concealed)');
  const key=node?revealed+node.textContent:'';
  const reset=key!==scrollKey||active&&!cardActive;
  cardActive=active;
  if(!active||!online){node?.firstElementChild?.getAnimations().forEach(a=>a.cancel());if(node)node.running=false;return}
  if(!reset&&node?.running)return;
  scrollKey=key;
  if(reset)scrollStart=performance.now();
  cancelAnimationFrame(scrollFrame);
  if(!node)return;
  node.running=true;
  const inner=node.firstElementChild;
  inner.getAnimations().forEach(a=>a.cancel());
  scrollFrame=requestAnimationFrame(()=>{
   if(!online||!node.isConnected||node.classList.contains('concealed'))return;
   const distance=node.scrollHeight-node.clientHeight;
   if(distance<2)return;
   const travel=distance*1000/(innerWidth*.012),duration=travel+7000;
   const animation=inner.animate([{transform:'translateY(0)',offset:0},{transform:'translateY(0)',offset:4000/duration},
    {transform:'translateY(-'+distance+'px)',offset:(4000+travel)/duration},{transform:'translateY(-'+distance+'px)',offset:1}],{duration,iterations:Infinity});
   animation.currentTime=Math.max(0,performance.now()-scrollStart)%duration
  })
 }
 const {requestArt,flights}=artworkLoader(api,images,failed,callbacks,()=>++seq,()=>online,result);
 let coverDelay,coverRetry,coverTarget;
 function loadCover(img,id,wide=false,retry=true){
  const current=()=>online&&tab===0&&img===coverTarget&&img.isConnected;
  if(!current())return;
  const key=(wide?'b':'p')+id;
  function missing(){
   if(!current())return;
   if(!wide){loadCover(img,id,true,retry);return}
   if(retry)coverRetry=setTimeout(()=>loadCover(img,id,false,false),61000)
  }
  requestArt(key,src=>{
   if(!current())return;
   if(!src){missing();return}
   img.onerror=()=>{images.delete(key);failed.set(key,Date.now()+60000);img.removeAttribute('src');missing()};
   img.onload=()=>{if(current())img.parentNode.classList.remove('coverPending')};
   img.classList.toggle('wideArt',wide);img.src=src
  })
 }
 function list(){
  if(mode==='search')return hits;
  if(sorted&&lastFilter===filter)return sorted;
  lastFilter=filter;
  return sorted=saved.filter(t=>filter==='All'||filter==='Movies'&&t.type==='movie'||filter==='TV Shows'&&t.type==='series'||filter==='Watched'&&t.watched||filter.startsWith('#')&&t.group===filter.slice(1)).sort((a,b)=>Number(!!b.pinned)-Number(!!a.pinned)||
   (view.sort==='A–Z'?byName(a,b):view.sort==='Newest year'?(parseInt(b.year)||0)-(parseInt(a.year)||0):view.sort==='Unwatched first'?Number(!!a.watched)-Number(!!b.watched):0)||recency(b)-recency(a))
 }
 const groups=()=>[...new Set(saved.map(t=>t.group).filter(Boolean))].sort();
 const filters=()=>['All','Movies','TV Shows','Watched',...groups().map(s=>'#'+s)];
 const bar=()=>mode==='search'?['Movies','TV Shows','Search again','Done']:['Add title','All','Movies','TV Shows','Watched','Collections','View','Sync'];
 let selectedId=null,adjusting=false,revealed='';
 function remember(t){
  if(watchSettings.lastPreview!==t.id){watchSettings.lastPreview=t.id;save()}
 }
 function preferred(titles){
  return titles.find(x=>x.id===watchSettings.lastPreview)||titles.reduce((a,b)=>!a||(b.activity||0)>(a.activity||0)?b:a,null)
 }
 function enterWatch(){
  if(mode==='search')closeSearch();
  let titles=list();
  if(!titles.length&&saved.length){filter='All';titles=list()}
  const t=titles.find(x=>x.id===selectedId)||preferred(titles);
  if(!t){row=button=cursor=0;return}
  selectedId=t.id;cursor=titles.indexOf(t);row=2;button=1;adjusting=false
 }
 function selected(){return find(selectedId)||list()[cursor]}
 function focusTitle(t){
  selectedId=t.id;
  if(!list().some(x=>x.id===t.id))filter='All';
  cursor=Math.max(0,list().findIndex(x=>x.id===t.id));row=1
 }
 function result(token,data){
  const cb=callbacks.get(token);callbacks.delete(token);if(cb)cb(data)
 }
 function fetchData(kind,id,q,cb){
  if(!api.listFetch){cb(null);return}
  const token=++seq;
  callbacks.set(token,data=>{let value=null;try{value=JSON.parse(data)}catch(e){}cb(value)});
  api.listFetch(token,kind,id,q)
 }
 function enrich(t,manual=false,done){
  if(pending.has(t.id)||!online)return;
  pending.add(t.id);retry.set(t.id,Date.now()+3600000);
  fetchData(t.type,t.id,'',info=>{
   pending.delete(t.id);
   if(info&&find(t.id)===t){
    if(!Object.keys(info.seasons).length&&Object.keys(t.seasons||{}).length)delete info.seasons;
    for(const key of ['description','date','runtime','year','status'])if(!info[key]&&t[key])delete info[key];
    t.originalName=info.name||t.originalName;delete info.name;
    matchIndex=null;Object.assign(t,info,{checked:Date.now()});store();
    if(tab===7){draw();clearTimeout(autoTimer)}
   }else if(manual)toast('Details unavailable · Saved title kept offline')
   if(done)done()
  })
 }
 function refreshOne(){
  if(side||!online||mode!=='browse'||dialog||tab!==7)return;
  const titles=list(),size=6,start=Math.floor(cursor/size)*size;
  const now=Date.now(),t=titles.slice(start,start+size)
   .filter(x=>(retry.get(x.id)||0)<now&&(!x.checked||x.type==='series'&&(!x.episodeNames||x===titles[cursor]&&!x.synopses)||x.type==='series'&&now-x.checked>(['Ended','Canceled'].includes(x.status)?30:1)*day))
   .sort((a,b)=>a===titles[cursor]?-1:b===titles[cursor]?1:(a.checked||0)-(b.checked||0))[0];
  if(t)enrich(t)
 }
 function pump(){
  if(!online||busy||tab!==7||!api.listImage)return;
  for(const img of root.querySelectorAll('img[data-key]')){
   const key=img.dataset.key;
   if(img.hasAttribute('src'))continue;
   if(images.has(key)){img.src=images.get(key);continue}
   if((failed.get(key)||0)>Date.now())continue;
   busy=key;
   requestArt(key,()=>{busy='';pump()});break
  }
 }
 function picture(parent,t,wide=false){
  const key=(wide?'b':'p')+t.id;
  if(reused.has(key)){parent.appendChild(reused.get(key));return}
  const img=document.createElement('img');
  img.dataset.key=key;img.alt='';img.decoding='async';
  img.onload=()=>img.classList.add('loaded');
  img.onerror=()=>{images.delete(key);failed.set(key,Date.now()+600000);img.remove()};
  if(images.has(key))img.src=images.get(key);
  parent.appendChild(img)
 }
 function ask(label,value,max,cb){
  requestText=cb;
  if(api.listInput)api.listInput(label,value,max);
  else{const v=prompt(label,value);if(v!==null)input(v.trim())}
 }
 function input(v){const fn=requestText;requestText=null;if(tab===7&&fn)fn(v)}
 function search(q){
  if(!q)return;
  mode='search';query=q;cursor=0;row=0;button=type==='movie'?0:1;hits=[];loading=true;dialog='';
  const key=type+':'+q.toLowerCase(),ticket=++scene;
  function done(data){
   if(ticket!==scene)return;
   hits=data||[];loading=false;row=hits.length?1:0;
   if(data){if(cache.size>=6)cache.delete(cache.keys().next().value);cache.set(key,{data,at:Date.now()})}
   else loading='failed';
   draw()
  }
  const prior=cache.get(key);
  if(prior&&Date.now()-prior.at<day)done(prior.data);
  else{draw();fetchData(type,'',q,done)}
 }
 function askSearch(){ask(type==='movie'?'Find a movie':'Find a TV show',mode==='search'?query:'',100,search)}
 function closeSearch(){
  fromWatch=false;++scene;mode='browse';hits=[];cursor=0;row=button=0;loading=false
 }
 const services=[
  ['Crunchyroll',['com.crunchyroll.crunchyroid','com.crunchyroll.crunchyroid.tv','com.crunchyroll.android.tv'],'crunchyroll.com'],
  ['Disney+',['com.disney.disneyplus'],'disneyplus.com','Disney Plus'],
  ['Hulu',['com.hulu.livingroomplus','com.hulu.plus'],'hulu.com'],
  ['Netflix',['com.netflix.ninja','com.netflix.mediaclient'],'netflix.com'],
  ['Paramount+',['com.cbs.ott','com.cbs.app'],'paramountplus.com','Paramount Plus'],
  ['Prime Video',['com.amazon.amazonvideo.livingroom','com.amazon.avod.thirdpartyclient'],'amazon.com','Amazon Prime Video']
 ];
 const plans=watchSettings.plans||(watchSettings.plans={});
 if(watchSettings.huluDisney===undefined){
  const apps=api.apps?nativeApps():[];
  watchSettings.huluDisney=!apps.some(x=>services[2][1].includes(x.id))
 }
 const checking=new Set(),offerKey=t=>t.type==='series'?t.season+'x'+t.episode:'movie';
 function offers(t){
  if(!api.subscriptions||!online||checking.has(t.id))return;
  const key=offerKey(t);
  if(key===t.offerKey&&Date.now()-t.offerTime<(t.offers?day:600000))return;
  const ticket=++seq;
  checking.add(t.id);
  callbacks.set(ticket,raw=>{
   checking.delete(t.id);
   if(find(t.id)!==t||key!==offerKey(t))return;
   const rows=raw?JSON.parse(raw):null;
   if(!rows&&t.offers&&key===t.offerKey){t.offerFailed=true}
   else{
    t.offers=rows&&services.flatMap(([name,ids,domain,alias])=>{
     const x=rows.find(r=>r.name===name||alias&&r.name===alias);
     if(!x)return [];
     let link='';
     try{const u=new URL(x.link);if(u.protocol==='https:'&&[domain,'primevideo.com'].some(d=>(d===domain||name==='Prime Video')&&(u.hostname===d||u.hostname.endsWith('.'+d))))link=u.href}catch(_){}
     return [{name,link}]
    });
    const disney=t.offers?.find(x=>x.name==='Disney+')?.link;
    if(disney&&disneyTitle(disney))t.disneyTitle=disney;
    t.offerKey=key;t.offerFailed=false
   }
   t.offerTime=Date.now();store();
   if(tab===7&&dialog&&list()[cursor]===t)draw();
   if(pendingDisney===t&&tab===7&&online&&!side&&!dialog&&selected()===t){pendingDisney=null;disneyLaunch(t)}
  });
  api.subscriptions(ticket,t.type,t.id,t.season,t.episode)
 }
 function availability(t){
  if(checking.has(t.id))return 'Checking subscription options…';
  if(t.offerKey!==offerKey(t)||!t.offers)return 'Streaming availability unknown';
  const names=t.offers.map(x=>x.name),marked=names.filter(n=>plans[n]);
  return (t.offerFailed?'Cached · ':'')+(marked.length?'Your ad-free plans · '+marked.join(', '):names.length?'Subscription · '+names.join(', ')+' · Ads depend on plan':'No supported subscription found')
 }
 function installed(name){
  const ids=services.find(x=>x[0]===name)?.[1]||[];
  const apps=nativeApps();
  return ids.find(id=>apps.some(x=>x.id===id))
 }
 function clearMatches(t,changed=true){
  delete t.matches;delete t.detected;matchIndex=null;
  if(changed){delete t.app;t.placed='';t.sourceChanged=Date.now()}
 }
 function selectService(t,name){
  if(!installed(name==='Hulu'&&watchSettings.huluDisney?'Disney+':name)){toast('Install '+name+' on your TV first');return}
  if(t.preferred!==name)clearMatches(t);
  t.preferred=name;t.updated=Date.now();store();focusTitle(t);open('edit');toast('Source saved · '+name)
 }
 function add(t){
  let entry=find(t.id);
  if(!entry){
   entry={...t,url:'',watched:false,season:1,episode:1,seasons:{},group:''};
   entry.updated=Date.now();matchIndex=null;saved.unshift(entry);store();toast('Added to My List')
  }
  const linked=fromWatch;closeSearch();filter='All';focusTitle(entry);if(linked)identify(entry);else open('edit');
  offers(entry);if(!entry.checked)enrich(entry,true)
 }
 function progress(t){
  if(t.type==='movie')return t.watched?'Watched':'Unwatched';
  const total=t.episodeCount||Object.values(t.seasons).reduce((a,b)=>a+b,0);
  return (t.watched?'Watched · ':'')+'S'+t.season+' · E'+t.episode+(total?'   /   '+total+' episodes':'')
 }
 let watchTimer,detectTimer,watchPage=0,detecting=false;
 function loadSaved(){if(!saved)saved=JSON.parse(api.library?api.library():'[]')}
 function bannerTitles(){
  loadSaved();
  return saved.filter(t=>!t.watched)
 }
 function bannerPoster(id,cb){
  requestArt('p'+id,src=>cb(src?src.split(',')[1]:''))
 }
 function recentShows(){
  loadSaved();
  const now=Date.now(),windowMs=watchSettings.days*day,cutoff=now-windowMs;
  const key=windowMs+'|'+view.home+'|'+view.limit;
  if(recentCache?.key===key&&now>=recentCache.at&&now<recentCache.until)return recentCache.rows;
  const rows=saved.filter(t=>!t.watched&&!t.hideHome&&t.activity>=cutoff&&(view.home==='All'||t.type===(view.home==='Movies'?'movie':'series'))).sort((a,b)=>b.activity-a.activity).slice(0,view.limit)
  const until=rows.length?Number(rows[rows.length-1].activity)+windowMs+1:Infinity;
  recentCache={key,at:now,until,rows};return rows
 }
 function resumeTile(items){
  clearTimeout(watchTimer);
  if(!watchSettings.enabled)return;
  const recent=recentShows();if(!recent.length||move)return;
  // Keep the mounted card while its titles and options are the same.
  const key=layout+JSON.stringify(watchSettings);
  if(resumeCard?.key===key&&resumeCard.shows===recent&&nodes.get(resumeCard)?.isConnected&&
   (watchSettings.cover===false||coverTarget?.parentNode===nodes.get(resumeCard))){items.unshift(resumeCard);resumeCard.rotate();return}
  const tile=resumeCard={id:'@resume',name:'Continue watching',glyph:'resume',shows:recent,key};
  items.unshift(tile);watchPage=Math.max(0,recent.findIndex(t=>t.id===watchId))
 }
 let browsing=false,watchId='';
 function cancelBrowse(){browsing=false;watchId='';$('#grid .watchTile')?.classList.remove('browsing')}
 function browse(k){
  const tile=items[pos];if(!tile?.shows)return false;
  if(k===82){cancelBrowse();watchOptions();return true}
  if(!browsing&&k!==23)return false;
  if(browsing&&k===23){cancelBrowse();resume(tile.current);return true}
  if(k===4||k===19||k===20){
   cancelBrowse();tile.paint();hintFor($('#hint'),'OK to browse   ·   Hold OK to customize');return k===4
  }
  browsing=true;
  if(k===21||k===22)watchPage=(watchPage+(k===21?-1:1)+tile.shows.length)%tile.shows.length;
  watchId=tile.shows[watchPage].id;tile.paint();return true
 }
 function paintResume(node,tile){
  const h=+watchSettings.size[0],w=+watchSettings.size[2];
  node.style.gridColumn='span '+w;node.style.gridRow='span '+h;
  if(h===2)node.style.height=({ '3x3':24.14,'4x3':23.984,'4x4':17.8,'5x4':17.8,'5x5':14.12 }[layout])+'vw';
  node.dataset.span=watchSettings.size;
  clearTimeout(watchTimer);
  const drawCard=()=>{
   const t=tile.shows[watchPage],same=tile.current===t&&coverTarget?.parentNode===node&&coverTarget.hasAttribute('src');
   tile.current=t;
   node.textContent='';node.classList.add('watchTile');
   node.classList.toggle('browsing',browsing);
   clearTimeout(coverDelay);clearTimeout(coverRetry);
   if(same)node.appendChild(coverTarget);
   else node.classList.toggle('coverPending',watchSettings.cover!==false);
   if(!same&&watchSettings.cover!==false){
    const cover=document.createElement('img');cover.className='watchPoster';cover.alt='';cover.decoding='async';
    node.appendChild(cover);coverTarget=cover;
    coverDelay=setTimeout(()=>loadCover(cover,t.id),images.has('p'+t.id)?0:120)
   }
   el(node,'watchLabel',browsing?'‹  '+(watchPage+1)+' / '+tile.shows.length+'  ›':'Continue watching');
   if(browsing)hintFor($('#hint'),'← → Browse   ·   OK to open   ·   Back to finish');
   const series=t.type==='series',key=t.season+'x'+t.episode;
   const label=series?'S'+t.season+' · E'+t.episode:'Movie';
   const title=view.spoilers==='Show'&&t.episodeNames?.[key],year=String(t.year||t.date||'').match(/\d{4}/)?.[0];
   const runtime=t.minutes?.[key]?t.minutes[key]+' min':t.runtime;
   const join=parts=>parts.filter(Boolean).join('  ·  ');
   el(node,'watchName',t.name);
   let line=join([label,w>1&&title,!series&&year]);
   if(h===1&&w>1)line=join([line,series&&year,(w===3||!title)&&runtime]);
   el(node,'watchEpisode',line);
   if(h===2){
    const details=join([series&&year,runtime,t.episodeCount&&t.episodeCount+' episodes',w===3&&t.status]);
    if(details)el(node,'watchFacts',details);
    if(w===3&&t.description)el(node,'watchSummary',t.description)
   }
   node.setAttribute('aria-label',join(['Continue watching',t.name,label,title,year,runtime]));
   el(node,'glaze')
  };
  tile.paint=drawCard;drawCard();
  function rotate(){
   if(!online||tab!==0||!node.isConnected)return;
   if((side||items[pos]!==tile)&&!menu&&!move&&banner<0){
    watchPage=(watchPage+1)%tile.shows.length;drawCard()
   }
   watchTimer=setTimeout(rotate,watchSettings.seconds*1000)
  }
  tile.rotate=()=>{
   clearTimeout(watchTimer);
   if(watchSettings.seconds&&tile.shows.length>1&&online)watchTimer=setTimeout(rotate,watchSettings.seconds*1000)
  };
  tile.rotate()
 }
 function resume(t){
  if(!t)return;
  tab=7;side=false;banner=-1;dialog='';filter='All';closeSearch();remember(t);focusTitle(t);row=2;button=1;render()
 }
 function advance(t,s,n){
  const count=t.seasons?.[s];
  if(!count||n<count)return [s,n+1];
  return t.seasons?.[s+1]?[s+1,1]:null
 }
 function updatePlayback(t,e){
  if(!t||e.time<=(t.activity||0))return;
  if(!find(t.id))saved.unshift(t);
  if(!e.browser){if(!t.url&&!t.preferred)t.app=e.app;if(!e.learned&&e.name===t.name&&t.detected!==e.name){t.detected=e.name;matchIndex=null}}t.activity=e.time;
  if(t.type==='series'&&e.episode){
   const s=e.season||t.season||1,n=e.episode;
   const next=e.complete?advance(t,s,n):null;
   // Rewatching an earlier episode should never rewind a manual checkpoint.
   const [season,episode]=next||[s,n];
   if(season>t.season||season===t.season&&episode>=t.episode){
    t.season=season;t.episode=episode;
    t.watched=!!(e.complete&&!next&&t.status==='Ended')
   }
  }else if(t.type==='movie'&&e.complete)t.watched=true;
  store()
 }
 let unknown=null,fromWatch=false;
 const episodeKey=v=>String(v||'').normalize('NFKC').toLowerCase().replace(/[\s.,!?:;'"“”‘’…–—_()\-]+/g,'');
 let confirming=null,matchIndex=null;
 const sourceKey=e=>e.browser?'browser':e.app||'';
 const usable=k=>k.length>=4&&k.length<=100&&!/^(?:pilot|finale|premiere|special|trailer|untitled|unknown|video|player|watch|stream|movie|crunchyroll|disneyplus|netflix|primevideo|hulu|paramountplus|part\d+|(?:season|episode|ep|s|e)\d+|s\d+e\d+|\d+)$/.test(k);
 function rememberMatch(t,e){
  if(!e||e.conflict||!sourceKey(e))return;
  const key=episodeKey(e.name);
  if(!usable(key)||!/[\p{L}]/u.test(key))return;
  const source=sourceKey(e);
  // A later explicit correction supersedes the previous association for this source.
  for(const other of saved)if(other!==t&&other.matches)
   other.matches=other.matches.filter(m=>m.source!==source||m.key!==key);
  const links=(t.matches||[]).filter(m=>m.source!==source||m.key!==key);
  links.push({source,key});
  t.matches=links.slice(-12);matchIndex=null
 }
 function getIndex(){
  if(matchIndex)return matchIndex;
  const names=new Map(),links=new Map();
  function put(map,k,t){if(k)map.set(k,map.has(k)&&map.get(k)!==t?null:t)}
  for(const t of saved){
   for(const n of [t.name,t.originalName,t.detected])put(names,episodeKey(n),t);
   for(const m of t.matches||[])put(links,m.source+'|'+m.key,t)
  }
  return matchIndex={names,links,episodes:null}
 }
 function episodeHits(keys,e,target){
  const index=getIndex();
  if(!index.episodes){
   const episodes=index.episodes=new Map();
   for(const t of saved){
    if(t.type!=='series')continue;
    for(const [code,title] of Object.entries(t.episodeNames||{})){
     const k=episodeKey(title);if(!usable(k))continue;
     if(!episodes.has(k))episodes.set(k,{t,code});
     else{
      const prior=episodes.get(k);
      if(Array.isArray(prior))prior.push({t,code});
      else episodes.set(k,[prior,{t,code}])
     }
    }
   }
  }
  let hit;
  for(const k of keys){
   const found=index.episodes.get(k);if(!found)continue;
   const prefer=target&&Array.isArray(found)&&found.some(x=>x.t===target);
   for(const {t,code} of Array.isArray(found)?found:[found]){
   if(prefer&&t!==target)continue;
   const [season,episode]=code.split('x').map(Number);
   if(!season||!episode||e.season&&season!==e.season||e.episode&&episode!==e.episode)continue;
   if(hit&&(hit.t!==t||hit.code!==code))return null;
   hit={t,season,episode,code}
   }
  }
  return hit
 }
 function resolveEvent(e){
  titleClues(e);
  if(e.conflict)return null;
  const {names,links}=getIndex(),key=episodeKey(e.name);
  const keys=new Set([e.name,e.episodeName,...(e.labels||[])].map(episodeKey).filter(usable));
  let target,learned=false;
  for(const k of new Set([key,...keys])){
   if(!k)continue;
   const alias=links.get(sourceKey(e)+'|'+k),direct=names.get(k);
   if(alias===null||direct===null&&!alias)return null;
   for(const title of [alias,direct]){
    if(!title)continue;
    if(target&&target!==title)return null;
    target=title
   }
   if(alias)learned=true
  }
  if(learned&&target)e.suggestedTitle=target.name;
  if(target&&e.episode&&target.type!=='series')return null;
  if(target&&e.season&&e.episode&&target.seasons?.[e.season]<e.episode)return null;
  const needEpisode=!target||target.type==='series'&&(
   !!e.episodeName||(!e.episode||!e.season)&&keys.size>1||learned&&!e.episode);
  if(needEpisode&&keys.size){
   const episodeKeys=target?Array.from(keys).filter(k=>names.get(k)!==target):keys;
   const hit=episodeKeys.length===0?undefined:episodeHits(episodeKeys,e,target);
   if(hit===null)return null;
   if(hit){
    if(target&&hit.t!==target)return null;
    return [hit.t,{...e,name:hit.t.originalName||hit.t.name,season:hit.season,episode:hit.episode}]
   }
  }
  if(!target)return null;
  if(target.type==='series'){
   e.suggestedTitle=target.name;
   if(e.episode&&!e.season){
    const seasons=Object.keys(target.seasons||{}).filter(s=>target.seasons[s]>=e.episode);
    if(seasons.length===1)e.season=+seasons[0];
    else return [target,{...e,episode:0}]
   }
   if(e.episode&&!(target.seasons?.[e.season]>=e.episode))return null;
  }else if(e.browser&&e.review&&!learned)return null;
  if(learned)return [target,{...e,learned:true}];
  return [target,e]
 }
 function identify(t){
  filter='All';focusTitle(t);open('progress');confirming=unknown;
  const s=unknown.season||t.season,n=unknown.episode;
  if(t.type==='series'&&n&&(!t.seasons[s]||n<=t.seasons[s])){
   draft.season=s;draft.episode=n;draft.watched=false
  }
  if(!unknown.browser&&!t.url&&!t.preferred)draft.app=unknown.app;draw()
 }

 function detect(){
  if(!online||!api.detectedShows||detecting)return;
  if(menu||move||dialog||studio||editor||editLook||browsing||banner>=0||mode==='search'){
   detectTimer=setTimeout(detect,2500);return
  }
  loadSaved();
  const now=Date.now(),events=JSON.parse(api.detectedShows()).filter(e=>now-e.time<7*day&&e.time>(prefs.seenShow||0)).sort((a,b)=>a.time-b.time);
  if(!events.length){const stamp=api.watchStamp?.();if(stamp>0&&now-stamp>=7*day){prefs.seenShow=stamp;save()}return}
  let dirty=false,unresolved=null,review=null;
  const heldTitle=tab===7?list()[cursor]:items[pos];
  for(let event of events){
   if(event.browser){
    event=browserGuess(event,saved);

   }
   const match=resolveEvent(event);
   if(!match){unresolved=event;continue}
   const [title,signal]=match;
   if(event.time<=(title.sourceChanged||0)||event.time<=(title.activity||0))continue;
   if(title.type==='series'){
    const s=signal.season||title.season,n=signal.episode;
    const next=signal.complete&&n?advance(title,s,n):null;
    const [season,episode]=next||[s,n];
    const same=season===title.season&&episode===title.episode;
    const finished=signal.complete&&!next&&title.status==='Ended';
    if(!n||season<title.season||season===title.season&&episode<title.episode||
       same&&!finished||signal.complete&&!next&&!finished){
     review={title,time:event.time};continue
    }
    if(review?.title===title)review=null
   }
   updatePlayback(title,signal);dirty=true
  }
  if(dirty){
   if(tab===7&&heldTitle)focusTitle(heldTitle);
   render();
   if(tab===0&&!side&&heldTitle){pos=Math.max(0,items.findIndex(x=>x.id===heldTitle.id));render(true)}
  }
  // Backfill pre-upgrade titles only on demand, one request at a time.
  if(unresolved&&!unresolved.conflict&&!unresolved.suggestedTitle&&usable(episodeKey(unresolved.name))&&navigator.onLine&&api.listFetch){
   const missing=saved.filter(t=>{
    if(t.type!=='series')return false;
    if(!t.episodeNames)return true;
    if(!t.checked||now-t.checked<day)return false;
    if(!Object.keys(t.episodeNames).length)return true;
    return t.status!=='Ended'&&now-t.checked>7*day&&(!unresolved.season||t.seasons?.[unresolved.season])
   }).sort((a,b)=>recency(b)-recency(a)).slice(0,3);
   const t=missing.find(x=>!pending.has(x.id)&&(retry.get(x.id)||0)<now);
   if(t&&backfills<2){
    backfills++;detecting=true;
    enrich(t,false,()=>{detecting=false;homeState()});return
   }
  }
  prefs.seenShow=events[events.length-1].time;save();
  for(const event of events)if(event.browser)api.consumeWeb?.(event.time);
  if(review&&(!unresolved||review.time>unresolved.time)){
   banner=-1;tab=7;side=false;filter='All';mode='browse';focusTitle(review.title);render();open('progress');
   toast('Check your episode · '+review.title.name);return
  }
  if(!unresolved)return;
  unknown=unresolved;fromWatch=false;
  const clue=String(unknown.name||unknown.episodeName||'').trim();
  const near=saved.filter(t=>clue.length>=4&&t.name.length>=4&&
    (clue.toLowerCase().includes(t.name.toLowerCase())||t.name.toLowerCase().includes(clue.toLowerCase())));
  unknown.suggestion=unknown.suggestedTitle||((near.length===1)?near[0].name:clue.replace(/^(?:Episode|Ep)\s*\d+$/i,'').slice(0,100));
  banner=-1;tab=7;side=false;filter='All';mode='browse';render();open('identify')
 }
 let backfills=0;
 function homeState(){
  clearTimeout(detectTimer);
  if(online&&api.detectedShows){
   const stamp=api.watchStamp?api.watchStamp():-1;
   if(stamp===-1||stamp>(prefs.seenShow||0))detectTimer=setTimeout(detect,900)
  }
  if(tab!==0||!online){clearTimeout(watchTimer);clearTimeout(coverDelay);clearTimeout(coverRetry);coverTarget=null;cancelBrowse()}
 }
 window.addEventListener('online',()=>{homeState()});
 let proposal=null;
 function estimate(t,elapsed){
  const duration=String(t.runtime||'').toLowerCase();
  const hours=+(duration.match(/(\d+)\s*h/)||[])[1]||0;
  const typical=hours*60+Number(duration.match(/(\d+)\s*m/)?.[1]||(/^\d+$/.test(duration)?duration:0));
  let s=t.season,n=t.episode,left=elapsed/60000,count=0,approx=false,finished=false;
  while(count<100){
   const exact=t.minutes?.[s+'x'+n],minutes=exact||typical;
   if(!minutes)return count?{season:s,episode:n,watched:false,approx:true}:null;
   const viewing=minutes-Math.min(3,minutes*.2);
   if(left<viewing){if(!count&&!exact)approx=true;break}
   if(!exact)approx=true;
   left-=viewing;count++;
   const next=advance(t,s,n);
   if(!next){finished=t.status==='Ended';break}
   [s,n]=next
  }
  return {season:s,episode:n,watched:finished,approx}
 }
 function linkedSite(pin){
  if(!pin?.url)return null;
  loadSaved();
  const linked=saved.filter(x=>x.type==='series'&&x.url===pin.url&&!x.preferred);
  return linked.length===1?linked[0]:null
 }
 let visitTimer;
 function checkVisit(){
  if(!online||!api.returnVisit)return;
  clearTimeout(visitTimer);
  // The visit and playback broadcasts can arrive in either order.
  visitTimer=setTimeout(readVisit,320)
 }
 // The player was told that something else was on. The title that opened it keeps its place.
 function answered(a){
  loadSaved();
  const s=+a.s||0,n=+a.n||0;
  if(a.kind==='have'){
   const t=find(a.id);if(!t)return;
   if(t.type==='series'){
    if(!s||!n||t.seasons?.[s]&&n>t.seasons[s])return;
    t.season=s;t.episode=n;t.watched=false
   }
   t.activity=Date.now();store();
   if(tab===7)focusTitle(t);render();toast(t.name+(t.type==='series'?' · S'+s+' E'+n:' · Now watching'));return
  }
  const name=String(a.name||'').trim().slice(0,100);
  if(a.kind!=='new'||!name)return;
  // Search for it now. Choosing a result adds the show at the episode given in the player.
  unknown={browser:true,name:'',season:s,episode:n,suggestion:name};
  clearTimeout(detectTimer);banner=-1;tab=7;side=false;filter='All';dialog='';type='series';fromWatch=true;
  render();search(name)
 }
 function readVisit(live=false){
  if(!online&&!live)return;
  const raw=live?api.liveReturnVisit?.():api.returnVisit();if(!raw)return;
  const v=JSON.parse(raw);if(v.going&&(!v.manualS||!v.manualE||v.site))return;if(v.answer){answered(v.answer);return}
  if(!v.manualS&&(watchSettings.estimate===false||v.elapsed<60000&&!v.steps))return;
  loadSaved();
  const signal=api.detectedShows&&JSON.parse(api.detectedShows()).find(e=>e.browser&&e.time>(prefs.seenShow||0)&&e.time>=(v.started||0)&&Date.now()-e.time<15000);
  const guess=signal&&browserGuess(signal,saved);
  const match=guess&&resolveEvent(guess);
  let t;
  if(v.site){
   const pin=JSON.parse(api.sites?.()||'[]').find(x=>x.id===v.site);
   t=match?.[0]||linkedSite(pin);
   if(!t||t.type!=='series'||t.sourceChanged>v.started)return;
   if(guess?.conflict||guess?.episode&&!match){homeState();return}
  }else{
   t=find(v.id);
   if(!t||t.type!=='series'||v.season!==t.season||v.episode!==t.episode)return
  }
  if(v.manualS>0&&v.manualE>0&&!v.site){
   let s=v.manualS,n=v.manualE;
   if(t.seasons?.[s]&&n>t.seasons[s])return;
   for(let i=0;i<v.steps;i++){const next=advance(t,s,n);if(!next)break;[s,n]=next}
   if(t.season===s&&t.episode===n&&!t.watched)return;
   t.season=s;t.episode=n;t.activity=Date.now();t.watched=false;place(t);store(!!v.going);
   if(online){if(tab===7)focusTitle(t);render();toast(t.name+' · S'+s+' E'+n)}return
  }
  if(v.steps>0&&(!match||match[0]===t)){
   let s=t.season,n=t.episode;
   for(let i=0;i<v.steps;i++){
    const next=advance(t,s,n);if(!next)break;[s,n]=next
   }
   if(s!==t.season||n!==t.episode){
    if(signal)api.consumeWeb?.(signal.time);
    t.season=s;t.episode=n;t.watched=false;t.activity=Date.now();store();
    if(tab===7)focusTitle(t);render();toast(t.name+' · S'+s+' E'+n);return
   }
  }
  if(v.declined)return;
  if(signal){
   if(match&&(match[0]!==t||match[1].episode&&(match[1].complete||match[1].episode!==t.episode||match[1].season&&match[1].season!==t.season))){homeState();return}
   api.consumeWeb?.(signal.time)
  }
  proposal={timed:v.timedPlayback,minutes:Math.floor(v.elapsed/60000),guess:estimate(t,v.elapsed)};
  clearTimeout(detectTimer);banner=-1;tab=7;side=false;mode='browse';focusTitle(t);render();open('estimate')
 }
 function disneyTitle(link){
  try{const u=new URL(link);return u.protocol==='https:'&&['www.disneyplus.com','disneyplus.com'].includes(u.host)&&!u.username&&!u.password&&/\/(browse\/entity-|series\/|movies?\/|video\/|play\/)/.test(u.pathname)}
  catch(_){return false}
 }
 function customDisney(t){
  ask('Disney+ title link · Blank clears override',t.disneyOverride||'',2048,v=>{
   if(v&&!disneyTitle(v)){toast('Paste a Disney+ title URL');return}
   if((t.disneyOverride||'')!==v||v&&t.preferred!=='Disney+')clearMatches(t);
   t.disneyOverride=v;
   if(v)t.preferred='Disney+';
   t.updated=Date.now();store();focusTitle(t);open('edit')
  })
 }
 function disneyLaunch(t){
  if(!installed('Disney+')){toast('Install Disney+ first');open('source');return}
  const link=t.disneyOverride||t.disneyTitle||t.offers?.find(x=>x.name==='Disney+')?.link||'';
  if(!link&&!checking.has(t.id)&&(!t.offerTime||t.offerKey!==offerKey(t)||Date.now()-t.offerTime>day))offers(t);
  if(!link&&checking.has(t.id)){toast('Looking for a Disney+ link…');pendingDisney=t;return}
  const target=link||t.disneyTitle||t.offers?.find(x=>x.name==='Disney+')?.link||'';
  t.activity=Date.now();store();focusTitle(t);draw();
  toast(target?"Opening in Disney+…":"Searching Disney+…");
  api.disneyOpen(disneyTitle(target)?target:'',t.originalName||t.name)
 }
 let pendingDisney=null;
 // The episode was chosen while this source was set. Titles from before this was recorded count once they moved on.
 function place(t){t.placed=t.url||'app'}
 function placed(t){return t.placed===undefined?t.season>1||t.episode>1:t.placed===(t.url||'app')}
 // Episode names and the other titles, in one compact text each. The player reads them in place.
 function playerClues(t){
  const seasons=Object.keys(t.seasons||{}).map(Number).filter(s=>s>0&&t.seasons[s]>0)
   .sort((a,b)=>Math.abs(a-t.season)-Math.abs(b-t.season)||b-a).slice(0,64);
  const plain=s=>String(s||'').replace(/[\x00-\x1f]+/g,' ').slice(0,150);
  let names='',shelf='',count=0;
  for(const s of seasons){
   let record=String(s);
   for(let n=1,last=Math.min(9999,t.seasons[s]);n<=last;n++)record+='\x1f'+plain(t.episodeNames?.[s+'x'+n]);
   if(names.length+record.length<80000)names+=record+'\x1e'
  }
  for(const x of saved.slice().sort((a,b)=>recency(b)-recency(a))){
   if(x===t||count>=300)continue;
   const series=x.type==='series';
   const line=[x.id,plain(x.name),series?x.season||1:0,series?x.episode||1:0,series?Object.entries(x.seasons||{}).map(e=>e.join(':')).join(','):''].join('\t');
   if(shelf.length+line.length>40000)break;
   shelf+=(shelf?'\n':'')+line;count++
  }
  return JSON.stringify({names,shelf,original:t.originalName&&t.originalName!==t.name?plain(t.originalName):'',placed:placed(t)})
 }
 function launch(t){
  if(api.disneyOpen&&(t.preferred==='Disney+'||t.preferred==='Hulu'&&watchSettings.huluDisney||
   !t.preferred&&!t.url&&(t.app==='com.disney.disneyplus'||watchSettings.huluDisney&&services[2][1].includes(t.app)))){
   disneyLaunch(t);return
  }
  if(t.preferred){
   const pkg=installed(t.preferred);
   if(!pkg){toast('Install '+t.preferred+' or choose another source');tab=7;side=false;focusTitle(t);render();open('source');return}
   const link=t.offerKey===offerKey(t)&&t.offers?.find(x=>x.name===t.preferred)?.link;
   t.activity=Date.now();store();if(tab===7)focusTitle(t);
   api.openSubscription(pkg,link||'');return
  }
  if(t.url||t.app){t.activity=Date.now();store();if(tab===7)focusTitle(t)}
  if(!t.url&&t.app){api.launch(t.app);return}
  if(!t.url){open('edit');return}
  dialog='';row=1;if(tab===7)draw();
  const focus=JSON.stringify({id:t.id,filter,counts:t.seasons,estimate:t.type==='series'&&watchSettings.estimate!==false,season:t.type==='series'?t.season:0,episode:t.type==='series'?t.episode:0});
  if(api.openTitle&&t.type==='series'&&view.webDetect==='On')api.openTitle(t.url,t.name,focus,playerClues(t));
  else if(api.listOpen)api.listOpen(t.url,t.name,focus)
 }
 function open(id){
  adjusting=false;
  if(row===2&&!dialog&&selected())cursor=list().indexOf(selected());
  confirming=null;dialog=id;choice=0;
  if(['edit','source','services'].includes(id)&&list()[cursor])offers(list()[cursor]);
  if(id==='progress'){const t=list()[cursor];draft={season:t.season,episode:t.episode,watched:t.watched}}
  draw()
 }
 function editUrl(t){
  ask('Website · Leave blank to clear',t.url,4096,v=>{
   if(v&&!/^https?:\/\//i.test(v)){
    if(/^[a-z][a-z0-9+.-]*:/i.test(v)&&!/^([a-z0-9.-]+):[0-9]+([/?#]|$)/i.test(v)){
     toast('Use an HTTP or HTTPS address');return
    }
    v='https://'+v
   }
   if(v&&!api.listURL(v)){toast('Enter a valid HTTP or HTTPS address');return}
   if(t.preferred||(t.url||'')!==v)clearMatches(t);
   delete t.preferred;t.url=v;t.updated=Date.now();store();focusTitle(t);open('edit')
  })
 }
 function group(t,name){
  t.group=name.slice(0,40);t.updated=Date.now();store();focusTitle(t);open('edit')
 }
 function controls(t){
  const pick=(label,fn,change)=>({label,fn,change});
  if(dialog==='view'){
   const cycle=(label,key,values)=>{
    const change=d=>{view[key]=values[(values.indexOf(view[key])+d+values.length)%values.length];if(key==='webDetect')api.webDetection?.(view.webDetect==='On');sorted=null;cursor=0;save();draw()};
    return pick(label+'  ·  '+view[key],()=>change(1),change)
   };
   return [cycle('Sort','sort',['Recent','A–Z','Newest year','Unwatched first']),cycle('Progress color','accent',Object.keys(accents)),cycle('Episode details','spoilers',['Show','Hide']),cycle('Backdrop','art',['On','Off']),cycle('Continue watching','home',['All','Movies','TV shows']),cycle('Home title limit','limit',[3,4,6,8,12]),cycle('Browser detection','webDetect',['On','Off']),pick('Done',()=>open(''))]
  }
  if(dialog==='identify'){
   const lookup=kind=>{type=kind;ask(kind==='series'?'What show did you watch?':'What movie did you watch?',unknown.suggestion||'',100,q=>{if(q){fromWatch=true;search(q)}})};
   return [pick('Find a TV show',()=>lookup('series')),pick('Find a movie',()=>lookup('movie')),pick('Skip this time',()=>open('')),
    ...list().map(x=>pick(x.name+(x.year?'  ·  '+x.year:''),()=>identify(x)))]
  }
  if(dialog==='estimate'){
   const g=proposal.guess;
   const buttons=[pick('Set season and episode',()=>open('progress')),pick('Keep saved progress',()=>open(''))];
   if(g)buttons.unshift(pick(g.watched?'Yes, finished series':'Yes, save S'+g.season+' E'+g.episode,()=>{
    t.season=g.season;t.episode=g.episode;t.watched=g.watched;t.activity=Date.now();place(t);store();focusTitle(t);open('');toast('Progress saved')
   }));
   return buttons
  }
  if(dialog==='start'){
   const pins=(api.sites?JSON.parse(api.sites()):[]).sort((a,b)=>order.indexOf(a.id)-order.indexOf(b.id));
   return [{id:'',name:'FMHY  ·  fmhy.net'},...pins].map(x=>pick(x.name,()=>{
    if(!api.browseSource){toast('Update Cove TV to browse for sources');return}
    dialog='';row=1;draw();api.browseSource(t.id,JSON.stringify({id:t.id,filter}),x.id)
   }))
  }
  if(dialog==='plans')return [...services.map(([name])=>pick(name+'  ·  '+(plans[name]?'Ad-free':'Unmarked'),()=>{plans[name]=!plans[name];save();draw()})),pick('Done',()=>open('services'))];
  if(dialog==='services'){
   const available=t.offerKey===offerKey(t)?t.offers||[]:[];
   return [pick('My ad-free plans',()=>open('plans')),...services.map(([name])=>{
    const listed=available.some(x=>x.name===name);
    return pick((name==='Hulu'&&watchSettings.huluDisney?'Hulu via Disney+':name)+(listed?(plans[name]?'  ·  Ad-free plan':'  ·  Subscription'):'  ·  Unverified'),()=>selectService(t,name))
   })]
  }
  if(dialog==='source')return [
   ...(t.preferred?[pick(t.url?'Use saved website':'Clear preferred app',()=>{clearMatches(t);delete t.preferred;store();open('edit')})]:[]),
   pick('Browse from…   ▾',()=>open('start')),
   pick('Enter URL manually',()=>editUrl(t)),
   pick('Streaming apps',()=>open('services')),
   pick('Hulu via Disney+  ·  '+(watchSettings.huluDisney?'On':'Off'),()=>{watchSettings.huluDisney=!watchSettings.huluDisney;for(const item of saved)if(item.preferred==='Hulu'||!item.preferred&&!item.url&&services[2][1].includes(item.app)) {const app=item.app;clearMatches(item);if(app)item.app=app}store();save();draw()}),
   pick(t.disneyOverride?'Change Disney+ title link':'Set Disney+ title link',()=>customDisney(t)),
   pick('Back',()=>open('edit'))
  ];
  if(dialog==='collections')return filters().map(f=>pick(f.replace(/^#/,''),()=>{filter=f;cursor=0;row=0;open('')}));
  if(dialog==='together')return [
   pick('Cancel',()=>open('edit')),
   ...(CoveProfiles.watching()?[pick('End Watch Together',()=>{CoveProfiles.together();open('')})]:[]),
   ...CoveProfiles.partners().map(({key,name})=>pick('Watch with '+name,()=>{CoveProfiles.together(t.id,key);open('')}))
  ];
  if(dialog==='assign')return [pick('New collection',()=>ask('Collection name','',40,v=>{if(v)group(t,v)})),pick('No collection',()=>group(t,'')),...groups().map(g=>pick(g,()=>group(t,g)))];
  if(dialog==='remove')return [pick('Keep title',()=>open('edit')),pick('Remove from My List',()=>{
   matchIndex=null;saved.splice(saved.indexOf(t),1);store();if(!filters().includes(filter))filter='All';open('')
  })];
  if(dialog==='progress'){
   const fields=[],nums=Object.keys(t.seasons).map(Number),max=t.seasons[draft.season]||9999;
   if(t.type==='series'){
    const cycle=(val,n,d)=>((val-1+d+n)%n)+1;
    const season=d=>{draft.season=nums.length?nums[(nums.indexOf(draft.season)+d+nums.length)%nums.length]:cycle(draft.season,999,d);draft.episode=Math.min(draft.episode,t.seasons[draft.season]||9999);draft.watched=false;draw()};
    const episode=d=>{draft.episode=cycle(draft.episode,max,d);draft.watched=false;draw()};
    fields.push(pick('‹   Season '+draft.season+(nums.length?' of '+nums.length:'')+'   ›',()=>season(1),season),
     pick('‹   Episode '+draft.episode+(t.seasons[draft.season]?' of '+max:'')+'   ›',()=>episode(1),episode))
   }
   const toggle=()=>{draft.watched=!draft.watched;draw()};
   return [...fields,pick(draft.watched?'Watched  ✓':'Unwatched',toggle,toggle),pick('Save progress',()=>{
    rememberMatch(t,confirming);Object.assign(t,draft);t.activity=Date.now();place(t);store();focusTitle(t);open('');toast('Progress saved')
   }),...(t.type==='series'&&!t.watched&&t.seasons?.[t.season]&&advance(t,t.season,t.episode)?[pick('Mark current episode complete',()=>{
    rememberMatch(t,confirming);[t.season,t.episode]=advance(t,t.season,t.episode);t.activity=Date.now();store();focusTitle(t);open('');toast('Next episode · S'+t.season+' E'+t.episode)
   })]:[])]
  }
  return [
   pick(t.preferred?'Source · '+t.preferred:t.url?'Change source':'Set source',()=>open('source')),
   pick('Viewing progress',()=>open('progress')),
   ...(typeof CoveProfiles!=='undefined'&&CoveProfiles.partners().length?[pick(
    CoveProfiles.watching()?.title===t.id?'Watching with '+CoveProfiles.watching().name:'Watch Together',()=>open('together'))]:[]),
   pick('Collection  ·  '+(t.group||'None'),()=>open('assign')),
   pick('Rename',()=>ask('Title',t.name,160,v=>{if(v){t.originalName=t.originalName||t.name;matchIndex=null;t.name=v;t.updated=Date.now();store();focusTitle(t);draw()}})),
   pick('Refresh details',()=>{if(!pending.has(t.id)){retry.delete(t.id);enrich(t,true);toast('Refreshing details')}else toast('Already refreshing')}),
   ...(t.matches?.length||t.detected?[pick('Forget playback matches',()=>{clearMatches(t,false);store();open('');toast('Playback matches cleared')})]:[]),
   pick('Remove title',()=>open('remove')),
   pick(t.pinned?'Unpin from top':'Pin to top',()=>{t.pinned=!t.pinned;store();focusTitle(t);open('')}),
   pick(t.hideHome?'Allow in Continue Watching':'Hide from Continue Watching',()=>{t.hideHome=!t.hideHome;store();open('')}),
   pick('Done',()=>open(''))
  ]
 }
 function mouseList(node,set){
  if(!node.classList.contains('action1'))resetWatch();
  if(!side&&node.classList.contains('lit'))return;
  if(side){clearTimeout(autoTimer);autoTimer=setTimeout(refreshOne,1300)}
  side=false;set();scrollSummary();if(adjusting){adjusting=false;paintEdit()}mouseFocus(node,'lit',root);
  document.querySelector('nav .active')?.classList.remove('active');
  lastSide=false
 }
 function option(parent,label,active,fn){
  const node=el(parent,'libBtn'+(active&&!side?' lit':''),label);
  node.onclick=()=>{if(side){side=false;render()}fn()};return node
 }
 function gridActions(){return actions.length>1&&!actions.some(a=>a.change)&&dialog!=='identify'}
 function panel(t){
  const box=el(root,'libPanel'),info=el(box,'libInfo'),buttons=el(box,'libControls');
  if(dialog==='identify'){
   el(info,'libHead','What did you watch?');
   el(info,'libMeta',unknown.suggestion?unknown.suggestion+'?'+(unknown.episode?'  ·  '+(unknown.season?'S'+unknown.season+' ':'')+'E'+unknown.episode:''):'Title unavailable');
   el(info,'libDesc','Choose a title from My List below, or search for a new one. Save progress to remember this match on this device. Close to skip this request.')
  }else if(dialog==='view'){
   el(info,'libHead','My List preferences');
   el(info,'libDesc','Select an option to cycle through its values. Hide episode details to avoid spoilers. Browser detection uses local playback titles, including website shortcuts. Turn it off here to skip browser matches.');
   el(info,'libOffers','Series progress  ·  '+view.accent).style.color=accents[view.accent]
  }else if(dialog==='collections'){
   el(info,'libHead','Collections');el(info,'libDesc','Choose a collection or open Edit on a title to create one.')
  }else{
   picture(info,t,true);el(info,'libHead',t.name);
   el(info,'libMeta',[t.date||t.year,t.runtime,progress(t)].filter(Boolean).join('   ·   '));
   if(dialog==='together')el(info,'libDesc','Share progress for this title with one other profile on this device. A missing title will be added. Ends when stopped, switching profiles or restarting Cove.');
   else if(dialog==='estimate'){
    const g=proposal.guess;
    el(info,'libDesc',proposal.minutes+(proposal.timed?' minutes of playback. ':' minutes on the website. ')+(g?
     'Estimated from '+(g.approx?'typical':'individual')+' episode lengths. '+(g.watched?'Did you finish the series?':'Are you on season '+g.season+', episode '+g.episode+'?'):'No runtime available. Where are you now?')+' Assumes skipped intros and credits.'+(proposal.timed?'':' Pauses and browsing count.'))
   }else if(dialog==='plans')el(info,'libDesc','Mark subscriptions you pay for without ads. Cove cannot verify billing, live ads or content exceptions.');
   else if(dialog==='services')el(info,'libDesc','WatchHub · Listings vary by region and episode. Choose an installed app. If a title link fails, the app opens instead.');
   else el(info,'libDesc',t.description||'Saved on this device');
   if(api.subscriptions&&['edit','source','services','progress'].includes(dialog))el(info,'libOffers',availability(t));
   if(t.url&&!t.preferred)el(info,'libUrl',t.url.split(/[?#]/)[0])
  }
  actions=controls(t);choice=Math.min(choice,actions.length-1);
  el(buttons,'libKicker',({view:'View options',plans:'Your ad-free plans',services:'Streaming apps',identify:'Match playback',estimate:'Check your progress',start:'Start browsing from',source:'Website source',edit:'Manage title',progress:'Viewing progress',remove:'Remove title?',assign:'Collection',collections:'Show collection'})[dialog]);
  const grid=gridActions(),limit=grid?10:7;
  if(grid){box.classList.add('actionGrid');buttons.classList.add('gridControls')}
  const start=grid?Math.floor(choice/limit)*limit:Math.max(0,choice-6);
  actions.slice(start,start+limit).forEach((a,n)=>{
   const node=option(buttons,a.label,choice===n+start,a.fn);
   node.mouseFocus=function(){mouseList(this,()=>choice=n+start)};
   if(a.change){node.textContent='';stepArrows(node,a.label.replace(/^‹\s*|\s*›$/g,''),d=>{choice=n+start;a.change(d)})}
  })
 }
 function selectBar(){
  if(mode==='search'){
   if(button===3)closeSearch();
   else if(button===2){askSearch();return}
   else{type=button?'series':'movie';search(query);return}
  }else if(!button){type=filter==='TV Shows'?'series':'movie';askSearch();return}
  else if(button===5){open('collections');return}
  else if(button===6){open('view');return}
  else if(button===7){CoveProfiles.manualSync();return}
  else{filter=bar()[button];cursor=0}
  draw()
 }
 let togetherId=null,pressTimer;
 function resetWatch(){
  clearTimeout(pressTimer);
  if(!togetherId)return;
  togetherId=null;
  const play=root.querySelector('.action1.togetherReady');
  if(play){
   play.classList.remove('togetherReady');
   play.lastChild.textContent='Watch';
   play.setAttribute('aria-label',play.normalLabel);
   if(!side&&row===2&&button===1&&!dialog)hintFor($('#hint'),cardHint(selected()))
  }
 }
 function armWatch(t,play){
  if(!play||dialog||side||row!==2||button!==1||selected()?.id!==t.id||primary(t)!=='Watch')return;
  togetherId=t.id;
  play.classList.add('togetherReady');
  play.lastChild.textContent='Watch Together';
  play.setAttribute('aria-label','Watch Together');
  hintFor($('#hint'),cardHint(t))
 }
 function watchClick(t){
  if(togetherId!==t.id)return launch(t);
  resetWatch();
  if(!CoveProfiles.partners().length){
   hintFor($('#hint'),cardHint(t));
   return toast('Create a second profile in Settings → Profiles first')
  }
  open('together')
 }
 function watchPointer(t,play){
  play.normalLabel=play.getAttribute('aria-label');
  let consumed=false;
  play.onpointerdown=e=>{
   if(e.button!==0||!e.isPrimary)return;
   consumed=false;clearTimeout(pressTimer);
   play.mouseFocus();
   pressTimer=setTimeout(()=>{
    if(!play.isConnected)return;
    armWatch(t,play);consumed=togetherId===t.id
   },[550,350,800][dash.hold]??550)
  };
  play.onpointerup=()=>clearTimeout(pressTimer);
  play.onpointercancel=()=>resetWatch();
  play.onpointerleave=e=>{
   if(e.pointerType==='mouse'||e.buttons)resetWatch()
  };
  play.oncontextmenu=e=>e.preventDefault();
  play.addEventListener('click',e=>{
   if(consumed&&e.detail){consumed=false;e.preventDefault();e.stopImmediatePropagation()}
  },true);
  if(togetherId===t.id)armWatch(t,play)
 }
 window.addEventListener('blur',resetWatch);
 function primary(t){return t?.url||t?.preferred||t?.app?'Watch':'Set source'}
 function posterHint(){
  const top=cursor<3?'All':'Previous row';
  return 'OK for '+(list()[cursor]?.id===selectedId?primary(selected()):'preview')+'   ·   ↑ '+top+'   ·   Hold OK to edit'
 }
 function cardHint(t){
  if(togetherId&&togetherId===t?.id&&button===1)return 'OK to choose a profile   ·   Move away to cancel';
  if(adjusting)return '↑ ↓ Episode   ·   ← → Season   ·   OK for menu   ·   Back to finish';
  if(button===3)return '↑ '+primary(t)+'   ·   OK to toggle description   ·   ↓ or → Progress';
  if(button===2)return (t?.type==='series'?'OK to adjust':'OK for watched status')+'   ·   ↑ or ← Description   ·   → '+(shelfStart+3<list().length?'Bottom row':'Top row');
  return (button===0?'OK to edit   ·   ← '+primary(t)+'   ·   → Top row':'OK to '+primary(t)+'   ·   ← Sidebar   ·   → Manage')+'   ·   ↑ All   ·   ↓ Description'
 }
 function stripHint(){return 'OK to select   ·   ↓ Posters   ·   Back for sidebar'}
 function paintEdit(){
  const node=root.querySelector('.action2');
  if(!node)return;
  node.style.setProperty('background',adjusting?'#ffe086':'', 'important');
  node.style.setProperty('color',adjusting?'#182031':'','important');
  hintFor($('#hint'),cardHint(selected()))
 }
 function activate(t){
  if(t.type!=='series'||adjusting){open('progress');return}
  adjusting=true;focusCard();paintEdit()
 }
 function stepEpisode(t,d,season=false){
  if(!adjusting){row=2;button=2;activate(t);return}
  const s=+t.season,n=+t.episode;
  let next;
  if(season){
   const nums=Object.keys(t.seasons||{}).map(Number).filter(i=>t.seasons[i]>0).sort((a,b)=>a-b);
   const target=nums.length?(d>0?nums.find(i=>i>s):nums.reverse().find(i=>i<s)):s+d;
   if(target==null||target<1||target>999)return;
   next=[target,Math.min(n,t.seasons?.[target]||9999)]
  }else if(n+d>=1&&n+d<=(t.seasons?.[s]||9999))next=[s,n+d];
  if(!next||next[1]>9999)return;
  [t.season,t.episode]=next;t.watched=false;t.activity=Date.now();place(t);
  store();focusTitle(t);row=2;button=2;draw()
 }
 let shelfStart=0,searchStart=0;
 function focusCard(){
  if(row!==2||button!==1)resetWatch();
  scrollSummary();
  const poster=root.querySelectorAll('.libPoster')[cursor-shelfStart],action=root.querySelector('.action'+button);
  if(!poster||!action){draw();return}
  root.querySelector('.lit')?.classList.remove('lit');
  (row===2?action:poster).classList.add('lit');
  hintFor($('#hint'),row===2?cardHint(selected()):posterHint())
 }
 function selectCard(t){if(mode==='search')return add(t);remember(t);if(t.id!==selectedId){selectedId=t.id;draw()}else{row=2;button=1;focusCard()}}
 function draw(){
  if(side||row!==2||dialog)cardActive=false;
  if(tab!==7)return;
  if(!saved)saved=JSON.parse(api.library?api.library():'[]');
  document.body.classList.add('inList');
  reused.clear();for(const img of root.querySelectorAll('img[data-key]'))reused.set(img.dataset.key,img);
  root.textContent='';
  clearTimeout(autoTimer);clearTimeout(artTimer);
  const titles=list(),searching=mode==='search';
  cursor=Math.min(cursor,Math.max(0,titles.length-1));
  if(row!==2||button!==2||side||dialog)adjusting=false;
  if(!searching&&!titles.some(x=>x.id===selectedId))selectedId=preferred(titles)?.id;
  if(side||row!==2||button!==1||dialog||searching||selectedId!==togetherId||primary(selected())!=='Watch')resetWatch();
  const expanded=!searching&&!dialog&&titles.length>0;
  root.classList.toggle('expanded',expanded);
  const dense=searching&&titles.length>5,capacity=expanded?6:dense?14:5;
  // Keep the shared row visible and reuse its decoded artwork.
  const windowStart=(prev,width)=>{
   const current=Math.floor(cursor/width),last=Math.max(0,Math.ceil(titles.length/width)-2);
   return width*Math.min(last,current,Math.max(current-1,prev/width))
  };
  if(expanded)shelfStart=windowStart(shelfStart,3);
  if(searching)searchStart=dense?windowStart(searchStart,7):0;
  const t=titles[cursor],start=expanded?shelfStart:searching?searchStart:0;
  root.classList.toggle('dense',dense&&!dialog);root.classList.toggle('singleLine',dense&&!dialog&&titles.length<=7);
  if(!t)row=0;
  hintFor($('#hint'),side?'Right for '+(t?primary(selected()):'Add title'):dialog?'OK to select   ·   Back to return':row===0?stripHint():searching?'OK to add   ·   Back to return':row===2?cardHint(selected()):posterHint());
  hintFor($('#hint2'),searching?'Metadata by Cinemeta':t?(cursor+1)+' of '+titles.length:'');
  if(dialog)panel(t);
  else{
   const strip=el(root,'libStrip');
   bar().forEach((s,n)=>{
    const node=option(strip,n===0&&!searching?'＋ '+s:s,row===0&&button===n,()=>{button=n;row=0;selectBar()});
    if(!searching&&s==='View'){
     node.classList.add('viewOptions');
     node.insertAdjacentHTML('afterbegin','<svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="2" y="3" width="8" height="18" rx="2.3" fill="currentColor" fill-opacity=".28"/><rect x="14" y="3" width="8" height="7" rx="2"/><path stroke="none" fill="currentColor" d="M18 12Q18.7 16.3 23 17Q18.7 17.7 18 22Q17.3 17.7 13 17Q17.3 16.3 18 12"/></svg>')
    }
    if(!searching&&s==='Sync'){
     node.classList.add('cloudSync');node.textContent='';
     node.insertAdjacentHTML('afterbegin','<svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M7 17H5a4 4 0 0 1 0-8 7 7 0 0 1 13 1 3.5 3.5 0 0 1 0 7h-1M12 11v10m-3-7 3-3 3 3"/></svg>');
     CoveProfiles.paint()
    }
    node.mouseFocus=()=>{mouseList(node,()=>{button=n;row=0});hintFor($('#hint'),stripHint())};
    if(searching?n===(type==='movie'?0:1):s===filter||n===5&&filter.startsWith('#'))node.classList.add('chosen')
   });
   el(root,'libKicker',searching?'Results for “'+query+'”':filter==='All'?'Your library':filter.replace(/^#/,''));
   if(!t){
    const empty=el(root,'libEmpty');
    el(empty,'libHead',searching?loading===true?'Searching…':loading?'Search unavailable':'No matches':saved.length?'No titles here yet':'Save your first title');
    el(empty,'libDesc',searching?'Choose Movies or TV Shows above, or try another search.':'Select Add title to find a movie or show. Your links and progress stay on this device.')
   }else{
    const shelf=expanded?el(root,'libShelf'):root;
    function preview(t){
     const hero=document.createElement('div');hero.className='libHero';
     const art=el(hero,'heroArt'),copy=el(hero,'heroCopy');
     hero.style.setProperty('--seriesAccent',accents[view.accent]);
     if(view.art==='On')picture(art,t,true);
     const code=offerKey(t),ep=t.episodeNames?.[code],summary=t.synopses?.[code];
     el(copy,'libHead',t.name);
     el(copy,'libMeta',[t.year,t.type==='series'?'S'+t.season+' · E'+t.episode:'Movie',t.minutes?.[code]?t.minutes[code]+' min':t.runtime,t.group].filter(Boolean).join('   ·   '));
     if(ep&&view.spoilers==='Show')el(copy,'heroEpisode',ep);
     const description=el(copy,'heroSummary');el(description,'summaryText',(view.spoilers==='Show'&&summary)||t.description||'Summary unavailable');
     const token=t.id+'/'+code;
     if(revealed!==token)revealed='';
     const series=t.type==='series',counts=Object.entries(t.seasons||{});
     const total=series?(t.episodeCount||counts.reduce((sum,[k,n])=>sum+Number(n),0)):1;
     const done=series?counts.reduce((sum,[k,n])=>sum+(+k<t.season?Number(n):0),0)+t.episode-1:0;
     const percent=t.watched?100:total?Math.max(0,Math.min(99,Math.round(done*100/total))):null;
     const tools=el(hero,'libTools'),track=el(tools,'seriesTrack');
     el(track,'seriesFill').style.width=(percent||0)+'%';
     el(tools,'seriesValue',percent===null?'—':percent+'%');
     const control=(parent,index,label,text,fn)=>{
      const node=el(parent,'heroAction action'+index+(!side&&row===2&&button===index?' lit':''),text);
      node.setAttribute('role','button');node.setAttribute('aria-label',label);
      node.mouseFocus=()=>{mouseList(node,()=>{row=2;button=index});hintFor($('#hint'),cardHint(t))};
      node.onclick=e=>{e.stopPropagation();side=false;row=2;button=index;fn()};return node
     };
     const guard=control(hero,3,'Spoiler guard','',()=>{
      revealed=revealed?'':token;updateGuard();focusCard()
     });
     function updateGuard(){
      const hidden=revealed!==token;
      description.classList.toggle('concealed',hidden);
      description.setAttribute('aria-hidden',String(hidden));
      guard.setAttribute('aria-expanded',String(!hidden));
      guard.textContent=hidden?'Spoiler guard  ·  Reveal description':'Hide description';
      guard.setAttribute('aria-label',guard.textContent);scrollSummary()
     }
     updateGuard();
     const edit=control(hero,0,'Edit title','',()=>open('edit'));
     edit.innerHTML='<svg viewBox="0 0 24 24"><path d="M4 16L16 4l4 4L8 20H4zM13 7l4 4" fill="none" stroke="currentColor" stroke-linejoin="round" stroke-width="2"/></svg>';
     const play=control(hero,1,'Open '+t.name,primary(t),()=>watchClick(t));
     play.insertAdjacentHTML('afterbegin','<svg viewBox="0 0 24 24"><path fill="currentColor" d="M6 3L21 12 6 21Z"/></svg>');
     if(primary(t)==='Watch')watchPointer(t,play);
     const selector=control(tools,2,series?'Choose season and episode':'Update watched status',series?'S'+t.season+' E'+t.episode:t.watched?'Watched':'Unwatched',()=>activate(t));
     if(series){
      el(hero,'episodeTotal',total?total+(total===1?' episode total':' episodes total'):'Episode count unavailable');
      const steps=el(selector,'episodeSteps');
      for(const d of [1,-1]){
       const step=el(steps,'episodeStep',d>0?'+':'−');
       step.setAttribute('aria-label',d>0?'Next episode':'Previous episode');
       step.onclick=e=>{e.stopPropagation();stepEpisode(t,d)}
      }
     }
     hero.mouseFocus=()=>play.mouseFocus();
     hero.onclick=()=>{side=false;row=2;button=1;draw()};
     return hero
    }
    if(expanded)shelf.appendChild(preview(selected()));
    const grid=el(shelf,'libGrid');
    titles.slice(start,start+capacity).forEach((x,n)=>{
     const card=el(grid,'libPoster'+(!side&&cursor===n+start&&row===1?' lit':''));
     el(card,'libFallback',x.name);picture(card,x);
     const known=searching?find(x.id):x;
     if(known)el(card,'libBadge',known.watched?'✓ Watched':searching?'Saved':x.type==='series'?'S'+x.season+'  E'+x.episode:x.year);
     if(known?.pinned)el(card,'libPin','Pinned');
     card.oncontextmenu=e=>{
      e.preventDefault();if(searching)return;
      if(!expanded){side=false;cursor=start+n;row=1;render();return}
      const changed=cursor!==start+n;
      mouseList(card,()=>{cursor=start+n;row=1});
      if(changed){

       labelText('#hint2',(cursor+1)+' of '+titles.length);
       clearTimeout(artTimer);artTimer=setTimeout(pump,160);
       clearTimeout(autoTimer);autoTimer=setTimeout(refreshOne,1300)
      }
      labelText('#hint',posterHint());open('edit')
     };
     card.mouseFocus=()=>{
      if(!side&&row===1&&cursor===start+n)return;
      if(!expanded){side=false;cursor=start+n;row=1;render();return}
      const changed=cursor!==start+n;
      mouseList(card,()=>{cursor=start+n;row=1});
      if(changed){

       labelText('#hint2',(cursor+1)+' of '+titles.length);
       clearTimeout(artTimer);artTimer=setTimeout(pump,160);
       clearTimeout(autoTimer);autoTimer=setTimeout(refreshOne,1300)
      }
      labelText('#hint',posterHint())
     };
     card.onclick=()=>{side=false;cursor=start+n;row=1;render();selectCard(x)}
    });
    if(!expanded)el(root,'libHead',t.name);
    if(!expanded)el(root,'libMeta',[t.type==='movie'?'Movie':'TV show',t.year,searching?(find(t.id)?'Already saved':'Select to add'):progress(t),t.group].filter(Boolean).join('   ·   '));

   }
  }
  if(adjusting)paintEdit();
  reused.clear();artTimer=setTimeout(pump,160);autoTimer=setTimeout(refreshOne,1300)
 }
 function key(k,longPress=false){
  pendingDisney=null;
  const titles=list(),t=row===2?selected():titles[cursor],wasGrid=row===1;
  if(adjusting&&!dialog){
   if(k===4){adjusting=false;paintEdit()}
   else if(k===23)open('progress');
   else if([19,20,21,22].includes(k))stepEpisode(t,k===19||k===22?1:-1,k>=21);
   return
  }
  if(dialog){
   if(k===4){if(dialog==='plans'){open('services');return}if(dialog==='services'||dialog==='start'){open('source');return}open(['assign','remove','source','together'].includes(dialog)?'edit':'');return}
   if(k===23){actions[choice].fn();return}
   if((k===21||k===22)&&actions[choice].change){actions[choice].change(k===21?-1:1);return}
   if([19,20,21,22].includes(k)){
    const grid=gridActions(),previous=choice,limit=grid?10:7;
    const start=grid?Math.floor(previous/limit)*limit:Math.max(0,previous-6);
    choice=choiceStep(choice,k,actions.length,grid?2:1);
    const nextStart=grid?Math.floor(choice/limit)*limit:Math.max(0,choice-6);
    if(start===nextStart){
     const nodes=root.querySelectorAll('.libControls .libBtn');
     if(nodes[choice-start]&&nodes[previous-start]){
      nodes[previous-start].classList.remove('lit');nodes[choice-start].classList.add('lit');return
     }
    }
   }
   draw();return
  }
  if(row===2&&t){
   if(k===22&&button===3){button=2;focusCard();return}
   if(k===21&&button===2){button=3;focusCard();return}
   if(k===21&&button===0){button=1;focusCard();return}
   if(k===21){side=true;row=1;render();return}
   if(k===22){
    if(button===1){button=0;focusCard();return}
    const adjacent=shelfStart+(button===2&&shelfStart+3<titles.length?3:0);
    row=1;
    if(cursor!==adjacent){cursor=adjacent;draw();return}
   }else if(k===4)row=1;
   else if(button===2&&k===19)button=3;
   else if(button===3&&k===19)button=1;
   else if(k===19){row=0;button=bar().indexOf('All');draw();return}
   else if(k===20)button=button===1||button===0?3:2;
   else if(k===82){if(longPress&&button===1&&primary(t)==='Watch')armWatch(t,root.querySelector('.action1'));else open('edit');return}
   else if(k===23){if(button===3)root.querySelector('.action3').click();else if(button===1)watchClick(t);else if(button===2)activate(t);else open('edit');return}
   focusCard();return
  }
  if(k===4){
   if(mode==='search')closeSearch();
   else{side=true;render();return}
  }else if(k===82&&t&&mode==='browse'){open('edit');return}
  else if(row===0){
   if(k===23){selectBar();return}
   if(k===20&&t)row=1;
   if(k===21&&button===0){side=true;render();return}
   if(k===21||k===22)button=Math.min(bar().length-1,button+(k===21?-1:1))
  }else if(row===1){
   if(k===21&&mode==="browse"&&cursor%3===0){row=2;button=cursor-shelfStart>=3?2:0;focusCard();return}
   if(k===23){selectCard(t);return}
   if(k===21&&!cursor){side=true;render();return}
   if(k===21||k===22)cursor=Math.min(titles.length-1,cursor+(k===21?-1:1));
   if(k===19){
    if(mode==='browse'&&cursor>=3)cursor-=3;
    else if(mode==='browse'){row=0;button=bar().indexOf('All')}
    else if(mode==='search'&&titles.length>5&&cursor>=7)cursor-=7;
    else{row=0;button=0}
   }
   if(k===20){
    if(mode==='browse'&&titles.length>cursor-cursor%3+3)cursor=Math.min(cursor+3,titles.length-1);
    else if(mode==='search'&&titles.length>5&&titles.length>cursor-cursor%7+7)cursor=Math.min(cursor+7,titles.length-1);
    else if(mode==='browse'){row=2;button=2}

   }

  }
  if(wasGrid&&row===1&&mode==='browse'){
   const poster=root.querySelectorAll('.libPoster')[cursor-shelfStart];
   if(poster){
    root.querySelector('.lit')?.classList.remove('lit');poster.classList.add('lit');
    hintFor($('#hint'),posterHint());labelText('#hint2',(cursor+1)+' of '+titles.length);return
   }
  }
  draw()
 }
 function leave(){
  resetWatch();
  scrollKey="";cardActive=false;cancelAnimationFrame(scrollFrame);
  adjusting=false;selectedId=null;revealed='';
  pendingDisney=null;
  ++scene;clearTimeout(autoTimer);clearTimeout(artTimer);
  root.textContent='';document.body.classList.remove('inList');dialog='';closeSearch();
  if(api.clearFocusList)api.clearFocusList()
 }
 function syncSafe(){return !dialog&&!adjusting&&mode==='browse'&&!togetherId}
 function cloudChanged(titles){
  saved=titles;matchIndex=null;invalidateLibrary();
  if(selectedId&&!find(selectedId))selectedId=null;
  if(tab===7){const selected=selectedId?list().findIndex(t=>t.id===selectedId):-1;if(selected>=0)cursor=selected}
 }
 function profileChanged(){
  leave();clearTimeout(visitTimer);clearTimeout(detectTimer);pending.clear();callbacks.clear();flights.clear();checking.clear();retry.clear();busy='';matchIndex=null;proposal=null;confirming=null;unknown=null;filter='All';saved=JSON.parse(api.library());invalidateLibrary();revision=api.sourceRevision?.();
 }
 function visible(v){
  if(!v){resetWatch();cancelAnimationFrame(scrollFrame);root.querySelector('.summaryText')?.getAnimations().forEach(a=>a.cancel())}
  if(typeof CoveProfiles!=='undefined')CoveProfiles.visibility(v);
  online=v;homeState();if(!v){adjusting=false;clearTimeout(coverDelay);clearTimeout(coverRetry);coverTarget=null;flights.clear();pendingDisney=null;detecting=false;backfills=0}
  if(!v){for(const id of pending)retry.delete(id);pending.clear();checking.clear();callbacks.clear();busy='';clearTimeout(autoTimer);clearTimeout(artTimer)}
  else{
   // SourceActivity writes the same private store while the launcher is paused.
   // Merge just URLs to keep pending metadata callbacks bound to their entries.
   if(saved&&api.library&&(!api.sourceRevision||revision!==api.sourceRevision())){
    revision=api.sourceRevision?.();
    const selected=tab===7&&mode==='browse'?list()[cursor]:null;
    const urls=new Map(JSON.parse(api.library()).map(x=>[x.id,x]));
    for(const t of saved)if(urls.has(t.id)){
     const x=urls.get(t.id);
     if(x.preferred!==t.preferred||x.url!==t.url||x.sourceChanged>(t.sourceChanged||0)){
      clearMatches(t);t.sourceChanged=x.sourceChanged||x.updated||Date.now()
     }
     t.preferred=x.preferred;t.url=x.url;t.updated=Math.max(t.updated||0,x.updated||0)
    }
    sorted=null;if(selected)focusTitle(selected)
   }
   if(tab===0&&items[0]?.id==='@resume')render();
   checkVisit();
   if(tab===7){if(loading===true&&!callbacks.size)loading='failed';draw()}
  }
 }
 if(api.listFocus){
  const last=api.listFocus();
  if(last){
   const prev=JSON.parse(last);saved=JSON.parse(api.library());invalidateLibrary();matchIndex=null;const t=find(prev.id);
   if(t){filter=prev.filter;focusTitle(t);side=false;tab=7}
  }
 }
 function wheel(delta,horizontal=false){
  if(adjusting){stepEpisode(selected(),-delta,horizontal);return}
  if(horizontal){key(delta>0?22:21);return}
  const count=list().length;if(!count)return;
  const width=mode==='browse'?3:7;
  if(count>width*2){
   const start=mode==='browse'?shelfStart:searchStart;
   const next=Math.min(Math.ceil(count/width)-2,Math.max(0,start/width+delta))*width;
   if(next===start)return;
   cursor=Math.min(count-1,next+((cursor-start)%(width*2)));
   if(mode==='browse')shelfStart=next;else searchStart=next
  }else cursor=Math.max(0,Math.min(count-1,cursor+delta));
  row=1;draw()
 }
 function cycle(delta){
  const tile=items[pos];if(!tile?.shows)return;
  if(!browsing)browse(23);browse(delta>0?22:21)
 }
 return {profileChanged,cloudChanged,syncSafe,liveVisit:()=>readVisit(true),libraryRevision:()=>libraryChanges,linkedSite,enterWatch,modal:()=>!!dialog,searchNow:()=>{if(mode!=='search')type=filter==='TV Shows'?'series':'movie';askSearch()},wheel,cycle,checkVisit,browse,cancelBrowse,bannerTitles,bannerPoster,draw,key,leave,result,input,visible,resumeTile,paintResume,resume,homeState}
})();
