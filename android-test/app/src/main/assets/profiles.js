// The native My List store is the active profile's projection. Private source
// links and device-specific metadata never enter the portable cloud document.
const CoveProfiles=(()=>{
 const api=window.Cove||{},format=globalThis.CoveSave;
 // Public endpoint only. OAuth secrets stay on the Worker.
 const syncHost='the-lineup',syncUrl='https://cove-sync.'+syncHost+'.workers.dev';
 const id=()=>Array.from(crypto.getRandomValues(new Uint8Array(16)),n=>n.toString(16).padStart(2,'0')).join('');
 const read=()=>JSON.parse(api.library?.()||'[]');
 // Copy only the mutable row shells. Stamps and inactive lists are immutable
 // during a transaction; copying their JSON would duplicate all metadata/art.
 const copyProfile=p=>({...p,titles:Object.fromEntries(Object.entries(p.titles).map(([k,v])=>[k,{...v}]))});
 const clone=s=>({...s,local:{...s.local},links:Object.fromEntries(Object.entries(s.links).map(([k,v])=>[k,{...v}])),
  save:{...s.save,profiles:{...s.save.profiles,[s.active]:copyProfile(s.save.profiles[s.active])}}});
 const changes=new WeakSet();
 let state=null,working=false,queued=null,next=0,answer='',inputAction=null,visible=true,focused=true,wakeTimer,manual=false;
 const quietMs=60000,listMs=5000,editMs=900;
 let live=false;
 const pollMs=()=>tab===7&&myList.syncSafe?.()===true?listMs:quietMs;
 let lastInput=Date.now(),generation=0;
 // The active connection lives at the top level for legacy Home installs.
 const fields=['owner','host','connected','autoMerge','lastSync','direction','revision','dirty','dirtyIds'];
 function swap(s,key){
  const old=s.links[s.active]={};
  for(const k of fields){if(k in s)old[k]=s[k];delete s[k]}
  s.active=key;
  for(const k of fields)if(k in (s.links[key]||{}))s[k]=s.links[key][k];
  delete s.links[key]
 }
 const portable=(s,key=s.active)=>({schema:1,profiles:{main:s.save.profiles[key]}});
 const single=save=>({schema:1,profiles:{main:format.clean(save).profiles.main}});
 let session=null,pending=null,migrating=false;
 function send(op,data,key=state.active){
  const nonce=id();
  pending={nonce,key,op};
  return api.profileCloud?.(op,syncHost,JSON.stringify(data),key,nonce)
 }
 try{
  const raw=api.profileState?.();
  state=raw?JSON.parse(raw):{device:id(),active:'main',local:{},save:{schema:1,profiles:{}}};
  if(!state.save.profiles.main)state.save.profiles.main={name:[0,'0'.repeat(32),'Home'],titles:{}};
  format.clean(state.save);
  if(!state.links){
   state.links={};migrating=true;
   if(state.active!=='main'){
    const active=state.active;state.active='main';swap(state,active)
   }
  }
  if(!state.save.profiles[state.active])throw Error('Invalid active profile');
 }catch(e){state=null}
 const current=()=>state?.save.profiles[state.active];
 const getName=p=>p.name[2];
 function capture(s=state,provided){
  const titles=provided||read(),p=s.save.profiles[s.active];
  if(format.record(p,titles,s.device,Date.now(),!s.initialized)){
   changes.add(s);
   const prior=state.save.profiles[s.active]?.titles||{};
   s.dirty=true;
   s.dirtyIds=[...new Set([...(s.dirtyIds||[]),...Object.keys(p.titles).filter(k=>Object.keys(p.titles[k]).some(f=>prior[k]?.[f]!==p.titles[k][f]))])];
  }
  s.initialized=true;
  s.local[s.active]=titles;
  return titles
 }
 function commit(s,titles,switched=false){
  delete s.local[s.active];
  if(!api.profileApply?.(JSON.stringify(s),JSON.stringify(titles),switched))throw Error('Could not save profiles');
  state=s;
 }
 function partners(){
  return Object.entries(state?.save.profiles||{}).filter(([key])=>key!==state.active)
    .map(([key,p])=>({key,name:getName(p)}))
 }
 function together(title,key){
  if(!key){session=null;toast('Watch Together ended');return}
  const partner=partners().find(x=>x.key===key);
  if(!partner||!current().titles[title]?.present[2])return toast('Save this title first');
  session={title,key,name:partner.name};toast('Watching with '+partner.name)
 }
 function mirror(s){
  if(!session)return;
  const {title,key}=session,row=s.save.profiles[s.active].titles[title];
  if(!row?.present[2]){session=null;return}
  const progress=row.progress[2],before=current().titles[title]?.progress[2];
  if(format.same(progress,before))return;
  const guest=copyProfile(s.save.profiles[key]),prior=guest.titles[title],old=prior?.present[2]&&prior.progress[2];
  // Launching an older episode must not undo a partner's later progress.
  if(old&&(old.watched&&!progress.watched||!progress.watched&&
   ((old.season||1)>(progress.season||1)||((old.season||1)===(progress.season||1)&&(old.episode||1)>(progress.episode||1)))))return;
  const list=format.list(guest,s.local[key]||[]);
  let item=list.find(x=>x.id===title);
  if(!item){item={id:title,...row.info[2],seasons:{},url:''};list.push(item)}
  for(const field of ['season','episode','watched','activity'])delete item[field];
  Object.assign(item,progress);
  format.record(guest,list,s.device,Date.now());
  s.save.profiles[key]=guest;s.local[key]=list;changes.add(s);
  const link=s.links[key];
  if(link){link.dirty=true;link.dirtyIds=[...new Set([...(link.dirtyIds||[]),title])]}
 }
 function touch(titlesNow,urgent=false){
  if(!state)return;
  // Stamp at edit time even while disconnected. Do not postpone revisions
  // until reconnect, which would make an older offline edit appear newer.
  try{
   const s=clone(state),titles=capture(s,titlesNow);
   mirror(s);
   if(changes.has(s)){commit(s,titles);generation++;if(state.connected&&state.autoMerge){if(urgent){live=true;next=0;sync()}else next=Date.now()+editMs;schedule()}}
  }catch(e){return}

 }
 function confirmSwitch(key,newName){
  show([['Close playback before switching profiles',()=>{}],['Switch profile',later(()=>switchTo(key,newName))],['Cancel',()=>{}]])
 }
 function switchTo(key,newName){
  if(!state||working||queued)return toast('Wait for sync to finish');
  try{
   const s=clone(state);capture(s);
   if(newName)s.save.profiles[key]={name:[Date.now(),s.device,newName],titles:{}};
   const titles=s.local[key]||format.list(s.save.profiles[key],[]);
   swap(s,key);s.local[key]=titles;
   commit(s,titles,true);session=preview=null;answer="";next=0;
   // Discard outstanding metadata, playback prompts and list view state.
   // The new native projection is loaded before anything is drawn.
   if(api.profileReload)api.profileReload();else location.reload()
  }catch(e){toast('Could not switch profiles. Your current list is unchanged.')}
 }
 function ask(label,value,cap,fn){
  inputAction=fn;api.profileInput?.(label,value,cap)
 }
 function input(value){
  const fn=inputAction;inputAction=null;
  value=String(value||'').trim();if(fn&&value)fn(value)
 }
 function editName(value){
  if(!state||working||queued)return;
  try{const s=clone(state),titles=capture(s),p=s.save.profiles[s.active];
   p.name=[Math.max(Date.now(),p.name[0]+1),s.device,value.slice(0,40)];s.dirty=true;commit(s,titles);generation++;next=Date.now()+editMs;schedule();paint();render();open()
  }catch(e){toast('Could not rename profile')}
 }
 function enterCode(){
  ask('Cove pairing code','',100,value=>{
   // Accept both the existing Worker’s full code and its shorter suffix.
   const parts=value.normalize('NFKC').replace(/[\s\u200b-\u200f\u2060]/g,'').split('.');
   const code=(parts.length===1?parts[0]:parts.length===2&&parts[0].toLowerCase()===syncHost?parts[1]:'').replace(/[-\u2010-\u2015]/g,'').toUpperCase();
   if(!/^[A-Z2-9]{12}$/.test(code))return toast('Enter the 12-character code from the Cove sign-in page');
   if(state.host&&state.host!==syncHost)return toast('This profile is associated with another sync service');
   working=true;answer='Connecting…';toast(answer);
   if(!send('claim',{code,owner:state.owner||''}))failed('Could not start sign-in')
  })
 }
 function connect(){
  if(working||queued)return toast('Wait for sync to finish');
  const rows=[];
  if(api.profileSignIn)rows.push(['Open sign-in in your PC browser',later(()=>{
   if(!api.profileSignIn())toast('Could not open your browser. Use the address shown here.');
   connect()
  })]);
  rows.push(['Enter pairing code',later(enterCode)],['Back',later(open)]);
  show(rows,'Visit on a phone or PC:\n'+syncUrl+'\nSign in with Google and enter the code here.');
 }
 function failed(message){pending=null;checking=false;live=false;working=manual=false;answer=message||'Offline · local saves are safe';next=Date.now()+300000;toast(answer);paint();schedule()}
 function safe(){return visible&&focused&&!menu&&!editor&&!editLook&&!studio&&banner<0&&(tab!==7||myList.syncSafe?.()===true)}
 let checking=false,preview=null;
 // This endpoint merges every request. Send no device records for comparison.
 function compare(){
  if(working||queued||!state.connected)return toast('Wait for sync to finish');
  if(!navigator.onLine)return failed('Offline · no comparison available');
  if(state.autoMerge)return toast('Stop automatic merges before comparing');checking=working=true;preview=null;answer='Checking Drive…';toast(answer);
  const save={schema:1,profiles:{main:{name:[0,'0'.repeat(32),'Home'],titles:{}}}};
  if(!send('sync',{owner:state.owner,save}))failed('Could not check Drive')
 }
 function summary(save){
  let count=0,time=0;
  for(const p of Object.values(save.profiles)){
   time=Math.max(time,p.name[0]);
   for(const row of Object.values(p.titles)){
    if(row.present[2])count++;
    for(const field of Object.values(row))time=Math.max(time,field[0])
   }
  }
  return {time,label:count+' titles · '+(time?new Date(time).toLocaleString():'date unknown')}
 }
 function review(){
  if(!preview||!safe())return;
  const cloud=preview;preview=null;
  const s=clone(state);capture(s);
  const a=summary(portable(s)),b=summary(cloud);
  const newer=!a.time||!b.time?'Age unknown':a.time===b.time?'Same timestamp':a.time>b.time?'Device newer':'Drive newer';
  const rows=[['Cancel',later(open)],['Host · upload and merge',later(()=>confirm(true))]];
  if(b.time||Object.keys(cloud.profiles.main.titles).length||Object.keys(cloud.profiles).length>1)
   rows.push(['Join · download only',later(()=>confirm(false))]);
  show(rows,getName(current())+' · '+newer+' (device clocks)\nDevice · '+a.label+'\nDrive · '+b.label);
  function confirm(host){
   show([['Cancel',later(open)], [host?'Upload and merge':'Replace device list for this profile',later(()=>{
    try{
     if(!safe()||working||!state.connected)return toast('Reopen Profiles to compare again');
     const now=clone(state);capture(now);
     if(!format.same(now.save,s.save))return compare();
     if(host)return sync(true);
     now.save.profiles[now.active]=cloud.profiles.main;now.autoMerge=false;delete now.revision;now.dirty=false;now.dirtyIds=[];
     const list=format.list(cloud.profiles.main,now.local[now.active]||[]);
     now.lastSync=Date.now();now.direction='Downloaded';
     commit(now,list,true);session=null;answer='Downloaded · Drive unchanged';toast(answer);
     if(api.profileReload)api.profileReload();else location.reload()
    }catch(e){failed('Could not download the save')}
   })]],host?'Uploads this profile and downloads merged changes. Newer edits and removals win on both devices.':'Replace this profile with this Drive snapshot? Local-only titles and progress will be lost. No local titles will be uploaded.')
  }
 }
 function payload(s,key=s.active){
  const link=key===s.active?s:s.links[key],p=s.save.profiles[key],revision=link.revision;
  if(!revision)return {owner:link.owner,protocol:2,save:portable(s,key)};
  const readOnly=!link.dirty;
  const titles={};
  if(!readOnly)for(const k of link.dirtyIds||[])if(p.titles[k])titles[k]=p.titles[k];
  const profile=readOnly?{name:[0,'0'.repeat(32),'Home'],titles}:{...p,titles};
  return {owner:link.owner,protocol:2,revision,readOnly,save:{schema:1,profiles:{main:profile}}}
 }
 function sync(force=false,mode='merge'){
  if(!force&&(!state?.autoMerge||checking||preview))return;
  if(!state||!state.connected||working||queued||(!safe()&&!live&&!force)||!force&&(!state.autoMerge||Date.now()<next))return;
  if(state.host!==syncHost){if(force)toast('This profile is associated with another sync service');return}
  if(!navigator.onLine){if(force)toast('Offline · local saves are safe');return}
  try{
   manual=force;working=true;answer=mode==='download'?'Downloading…':mode==='upload'?'Uploading…':'Syncing…';if(force)toast(answer);paint();
   next=Date.now()+pollMs();
   // A download contains no device titles. The existing merge endpoint returns the full cloud save.
   const request=mode==='download'?{owner:state.owner,protocol:2,readOnly:true,save:{schema:1,profiles:{main:{name:[0,'0'.repeat(32),'Home'],titles:{}}}}}:payload(state);
   if(!send('sync',request))failed('Could not start sync')
   else if(pending){pending.generation=generation;pending.mode=mode}
  }catch(e){failed('Local save could not be prepared')}
 }
 // Only send guest updates when that profile opted in to automatic merges.
 let retryGuest=0;
 function syncPartner(){
  if(!state||working||queued||preview||!safe()||!navigator.onLine||Date.now()<retryGuest)return;
  const key=Object.keys(state.links).find(k=>{
   const l=state.links[k];return l.dirty&&l.connected&&l.autoMerge&&l.host===syncHost
  });
  if(!key)return;
  const link=state.links[key];
  working=true;retryGuest=Date.now()+60000;
  if(!send('sync',payload(state,key),key))failed('Partner sync pending');else if(pending)pending.generation=generation
 }
 function result(operation,raw,nonce){
  if(!pending||pending.op!==operation||nonce!==undefined&&pending.nonce!==nonce)return;
  const {key,generation:sent,mode}=pending;pending=null;
  try{
   const r=typeof raw==='string'?JSON.parse(raw):raw;
   if(key!==state.active){
    if(r.error)return failed('Partner sync pending · '+r.error);
    const s=clone(state),titles=capture(s),link=s.links[key];
    if(r.unchanged){working=false;paint();schedule();return}
    const remote=single(r.save),merged=format.merge(portable(s,key),remote).profiles.main;
    s.save.profiles[key]=merged;s.local[key]=format.list(merged,s.local[key]||[]);
    acknowledge(link,r,sent,merged,remote.profiles.main);
    link.lastSync=Date.now();link.direction='Merged';
    commit(s,titles);working=false;paint();schedule();return
   }
   if(r.error)return failed(r.error);
   if(operation==='claim'){
    if(!/^[A-Za-z0-9_-]{43}$/.test(r.owner)||r.host!==syncHost||state.owner&&state.owner!==r.owner)throw Error('Account mismatch');
    if(Object.values(state.links).some(link=>link.owner===r.owner)){
     api.profileForget?.(state.active);
     return failed('That Google account is already linked to another profile')
    }
    const s=clone(state),titles=capture(s);
    s.owner=r.owner;s.host=r.host;s.connected=true;s.autoMerge=false;delete s.revision;s.dirty=true;commit(s,titles);
    working=false;answer='Google Drive connected';next=0;toast(answer);if(safe())open();return
   }
   if(operation!=='sync')throw Error('Unknown operation');
   if(checking){preview=single(r.save);checking=working=false;answer='Connected · comparison ready';review();return}
   if(r.unchanged){
    working=false;answer=state.dirty?'Changes pending':'Up to date';if(manual)toast(answer);manual=false;paint();if(live&&state.dirty){next=0;sync()}else live=false;schedule();return
   }
   queued={remote:single(r.save),response:{revision:r.revision,delta:r.delta},sent,mode};working=false;apply();schedule()
  }catch(e){failed('Sync response could not be accepted. Local saves are safe.')}
 }
 function acknowledge(link,r,sent,merged,remote){
  if(typeof r.revision==='string'&&r.revision.length<=240){
   link.revision=r.revision;
   if(sent===generation){
    link.dirtyIds=Object.keys(r.delta?remote.titles:merged.titles).filter(k=>!format.same(merged.titles[k],remote.titles[k]));
    link.dirty=link.dirtyIds.length>0||!format.same(merged.name,remote.name)||!format.same(merged.avatar,remote.avatar);
   }
  }else{
   // Older Worker: continue using full merges until it supports revisions.
   delete link.revision;
   if(sent===generation){link.dirty=!format.same(merged,remote);link.dirtyIds=[]}
  }
 }
 function apply(){
  if(!queued||(!safe()&&!live))return;
  try{
   const s=clone(state),old=capture(s);
   const {remote,response,sent,mode}=queued;
   s.save.profiles[s.active]=format.merge(portable(s),remote).profiles.main;
   acknowledge(s,response,sent,s.save.profiles[s.active],remote.profiles.main);
   s.local[s.active]=format.list(s.save.profiles[s.active],old);
   const titles=s.local[s.active];s.lastSync=Date.now();s.direction=mode==='download'?'Downloaded':mode==='upload'?'Uploaded':'Merged';
   commit(s,titles);queued=null;answer=mode==='download'?'Downloaded · local edits kept':mode==='upload'?'Uploaded and merged':'Synced';if(manual)toast(answer);manual=false;
   const sendAgain=live&&s.dirty;live=false;
   next=Date.now()+(s.dirty&&s.revision?editMs:pollMs());paint();
   if(!format.same(old,titles)){if(myList.cloudChanged)myList.cloudChanged(titles);else myList.profileChanged();if(visible&&focused)render()}
   if(sendAgain){live=true;next=0;sync()}schedule()
  }catch(e){queued=null;failed('Could not apply cloud save. Local saves are safe.')}
 }
 function disconnect(){
  if(working||queued)return toast('Wait for sync to finish');
  if(!api.profileForget?.(state.active))return toast('Could not disconnect');
  try{const s=clone(state),titles=capture(s);preview=null;s.connected=false;delete s.revision;commit(s,titles);answer='Disconnected · lists kept on device';toast(answer);open()}catch(e){failed('Reconnect Google Drive')}
 }
 // Shared launcher menu (controller arrows, OK, Back, mouse).
 function show(rows,note){menu=rows;menu.profile=true;menu.title='Profiles · '+getName(current());if(note)menu.note=note;opt=0;dialog()}
 const later=fn=>()=>setTimeout(fn,0);
 function open(){
  if(!state)return toast('Profiles could not be loaded. Existing My List is safe.');
  const p=current(),rows=[[getName(p)+' · Active',()=>{ }]];
  rows[0].avatar=p;
  for(const [key,other] of Object.entries(state.save.profiles))if(key!==state.active){const row=['Switch to '+getName(other),later(()=>confirmSwitch(key))];row.avatar=other;rows.push(row)}
  if(Object.keys(state.save.profiles).length<20)rows.push(['Create profile',later(()=>ask('Profile name','',40,v=>confirmSwitch(id(),v.slice(0,40))))]);
  rows.push(['Customize profile icon',later(customize)]);
  rows.push(['Rename active profile',later(()=>ask('Profile name',getName(p),40,editName))]);
  if(session)rows.push(['End Watch Together · '+session.name,later(()=>{together();open()})]);
  if(state.connected){
   rows.push([answer||(state.lastSync?(state.direction||'Last synced')+' '+new Date(state.lastSync).toLocaleString():'Google Drive connected'),()=>{}],
    ['Upload now · merge to Drive',later(()=>sync(true,'upload'))],['Download now · keep local edits',later(()=>sync(true,'download'))],
    [state.autoMerge?'Sync now · two-way merge':'Compare saves · manual sync',state.autoMerge?later(()=>sync(true)):later(()=>show([['Cancel',later(open)],['Compare',later(compare)]],'No device titles sent. If Drive has no save, Cove creates an empty one.'))],[state.autoMerge?'Stop automatic merges':'Enable automatic merging',later(()=>show([['Cancel',later(open)],[state.autoMerge?'Use manual sync':'Enable two-way merge',later(()=>{
    if(working||queued)return toast('Wait for sync to finish');
    const s=clone(state),titles=capture(s);s.autoMerge=!s.autoMerge;commit(s,titles);next=0;schedule();open()
   })]],state.autoMerge?'Switch to manual sync?':'Automatically upload and download this profile, including removals? Newer changes win.'))],['Reconnect Google Drive',later(connect)],['Disconnect (keep local lists)',later(disconnect)])
  }else {if(answer)rows.push([answer,()=>{}]);rows.push(['Connect Google Drive',later(connect)])}
  rows.push(['Close',()=>{}]);
  show(rows)
 }
 function avatar(node,p=current()){
  if(!node||!p)return;
  const v=p.avatar?.[2]||format.avatarDefault;
  const glyph=v.symbol==='initial'?Array.from(getName(p).trim())[0]?.toUpperCase()||'?':v.symbol;
  if(node.textContent!==glyph)node.textContent=glyph;
  node.style.setProperty('--avatar-color',v.color);
  node.dataset.pattern=v.pattern;
 }
 function paint(){
  if(typeof document==='undefined')return;
  const node=document.querySelector('#profileIcon');
  if(node&&state){avatar(node);node.title='Profiles · '+getName(current());node.setAttribute('aria-label',node.title)}
  const cloud=document.querySelector('.cloudSync');
  if(cloud){cloud.dataset.sync=working?'busy':state?.connected?(state.dirty?'pending':'ready'):'offline';cloud.title=answer||'Sync My List';cloud.setAttribute('aria-label',cloud.title)}
 }
 function customize(){
  const v=current().avatar?.[2]||format.avatarDefault;
  const choices=(label,field,values)=>later(()=>show([['Back',later(customize)],...values.map(value=>{
   const row=[(value===v[field]?'✓ ':'')+value,later(()=>setAvatar({...v,[field]:value}))];
   row.avatar={name:current().name,avatar:[0,state.device,{...v,[field]:value}]};return row
  })],label));
  show([['Icon · '+v.symbol,choices('Choose an icon','symbol',format.symbols)],
   ['Color',choices('Choose a color','color',format.colors)],
   ['Pattern · '+v.pattern,choices('Choose a pattern','pattern',format.patterns)],['Done',later(open)]])
 }
 function setAvatar(v){
  if(working||queued)return toast('Wait for sync to finish');
  try{const s=clone(state),titles=capture(s),p=s.save.profiles[s.active];
   p.avatar=[Math.max(Date.now(),(p.avatar?.[0]||0)+1),s.device,v];
   s.dirty=true;commit(s,titles);generation++;next=Date.now()+editMs;paint();schedule();customize()
  }catch(e){toast('Could not save profile icon')}
 }
 function manualSync(){
  if(!state?.connected)return open();
  if(working||queued)return toast('Sync already in progress');
  show([['Upload now · merge to Drive',later(()=>sync(true,'upload'))],['Download now · keep local edits',later(()=>sync(true,'download'))],['Sync now · two-way merge',later(()=>sync(true))],['Back',later(open)]],'My List cloud sync')
 }
 function tick(){
  wakeTimer=null;
  if(!live&&(!visible||!focused))return;
  apply();if(visible&&focused){review();syncPartner()}sync();
  schedule()
 }
 function schedule(){
  clearTimeout(wakeTimer);wakeTimer=null;
  if(!state||working||(!live&&(!visible||!focused)))return;
  const guest=Object.values(state.links).some(l=>l.dirty&&l.connected&&l.autoMerge);
  if(!queued&&!preview&&!guest&&!(state.connected&&state.autoMerge))return;
  if(!queued&&!preview&&!guest&&!state.dirty&&Date.now()-lastInput>120000)return;
  const activeDelay=state.connected&&state.autoMerge?Math.max(500,next-Date.now()):Infinity;
  const delay=queued||preview?1000:Math.min(activeDelay,guest?Math.max(1000,retryGuest-Date.now()):Infinity);
  wakeTimer=setTimeout(tick,Math.max(safe()||live?500:2000,delay))
 }
 function activity(){
  const now=Date.now(),wasIdle=now-lastInput>120000;lastInput=now;
  if(wasIdle){next=0;schedule()}
 }
 function enterList(){if(visible&&focused&&state?.autoMerge){lastInput=Date.now();if(next>Date.now()+listMs)next=0;schedule()}}
 function start(){
  if(!state||!api.profileApply)return;
  try{const s=clone(state),titles=capture(s);if(migrating||!state.initialized||changes.has(s))commit(s,titles)}catch(e){toast('Could not initialize profiles');return}
  paint();schedule();
  window.addEventListener('online',()=>{next=0;schedule()});
  if(typeof document!=='undefined'){
   document.addEventListener('pointerdown',activity,{passive:true});
   document.addEventListener('keydown',activity,{passive:true});
   document.addEventListener('visibilitychange',()=>visibility(!document.hidden))
  }
 }
 function visibility(v){if(visible===v)return;visible=v;if(v){lastInput=Date.now();next=0;apply();review()}schedule()}
 function focus(v){if(focused===v)return;focused=v;if(v){lastInput=Date.now();next=0;apply();review()}schedule()}
 return {partners,together,watching:()=>session,open,input,result,touch,start,visibility,focus,activity,enterList,avatar,paint,manualSync,name:()=>state?getName(current()):'Home'}
})();
