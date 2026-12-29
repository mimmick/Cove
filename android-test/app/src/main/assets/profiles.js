// The native My List store is the active profile's projection. Private source
// links and device-specific metadata never enter the portable cloud document.
const CoveProfiles=(()=>{
 const api=window.Cove||{},format=globalThis.CoveSave;
 // Public endpoint only. OAuth secrets stay on the Worker.
 const syncHost='the-lineup',syncUrl='https://cove-sync.'+syncHost+'.workers.dev';
 const id=()=>Array.from(crypto.getRandomValues(new Uint8Array(16)),n=>n.toString(16).padStart(2,'0')).join('');
 const read=()=>JSON.parse(api.library?.()||'[]');
 const clone=o=>JSON.parse(JSON.stringify(o));
 let state=null,working=false,queued=null,next=0,answer='',inputAction=null,visible=true;
 // The active connection lives at the top level for legacy Home installs.
 const fields=['owner','host','connected','autoMerge','lastSync','direction'];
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
 function capture(s=state){
  const titles=read(),p=s.save.profiles[s.active];
  format.record(p,titles,s.device,Date.now(),!s.initialized);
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
  const guest=s.save.profiles[key],prior=guest.titles[title],old=prior?.present[2]&&prior.progress[2];
  // Launching an older episode must not undo a partner's later progress.
  if(old&&(old.watched&&!progress.watched||!progress.watched&&
   ((old.season||1)>(progress.season||1)||((old.season||1)===(progress.season||1)&&(old.episode||1)>(progress.episode||1)))))return;
  const list=format.list(guest,s.local[key]||[]);
  let item=list.find(x=>x.id===title);
  if(!item){item={id:title,...row.info[2],seasons:{},url:''};list.push(item)}
  for(const field of ['season','episode','watched','activity'])delete item[field];
  Object.assign(item,progress);
  format.record(guest,list,s.device,Date.now());
  s.local[key]=list;
  const link=s.links[key];
  if(link?.connected&&link.autoMerge)link.dirty=true
 }
 function touch(){
  if(!state)return;
  // Stamp at edit time even while disconnected. Do not postpone revisions
  // until reconnect, which would make an older offline edit appear newer.
  try{
   const s=clone(state),titles=capture(s);
   mirror(s);
   if(!format.same(s.save,state.save))commit(s,titles);
  }catch(e){return}
  if(state.owner&&state.connected)next=Math.min(next||Infinity,Date.now()+60000)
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
   p.name=[Math.max(Date.now(),p.name[0]+1),s.device,value.slice(0,40)];commit(s,titles);touch();render();open()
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
 function failed(message){pending=null;checking=false;working=false;answer=message||'Offline · local saves are safe';next=Date.now()+300000;toast(answer)}
 function safe(){return visible&&tab!==7&&!menu&&!editor&&!editLook&&!studio&&banner<0}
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
     now.save.profiles[now.active]=cloud.profiles.main;now.autoMerge=false;
     const list=format.list(cloud.profiles.main,now.local[now.active]||[]);
     now.lastSync=Date.now();now.direction='Downloaded';
     commit(now,list,true);session=null;answer='Downloaded · Drive unchanged';toast(answer);
     if(api.profileReload)api.profileReload();else location.reload()
    }catch(e){failed('Could not download the save')}
   })]],host?'Uploads this profile and downloads merged changes. Newer edits and removals win on both devices.':'Replace this profile with this Drive snapshot? Local-only titles and progress will be lost. No local titles will be uploaded.')
  }
 }
 function sync(force=false){
  if(!force&&(!state?.autoMerge||checking||preview))return;
  if(!state||!state.connected||working||queued||!safe()||!force&&Date.now()<next)return;
  if(state.host!==syncHost){if(force)toast('This profile is associated with another sync service');return}
  if(!navigator.onLine){if(force)toast('Offline · local saves are safe');return}
  try{
   const s=clone(state),titles=capture(s);commit(s,titles);
   working=true;answer='Uploading and merging…';toast(answer);next=Date.now()+300000;
   if(!send('sync',{owner:s.owner,save:portable(s)}))failed('Could not start sync')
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
  if(!send('sync',{owner:link.owner,save:portable(state,key)},key))failed('Partner sync pending')
 }
 function result(operation,raw,nonce){
  if(!pending||pending.op!==operation||nonce!==undefined&&pending.nonce!==nonce)return;
  const {key}=pending;pending=null;
  try{
   const r=typeof raw==='string'?JSON.parse(raw):raw;
   if(key!==state.active){
    if(r.error)return failed('Partner sync pending · '+r.error);
    const s=clone(state),titles=capture(s),link=s.links[key];
    const remote=single(r.save),merged=format.merge(portable(s,key),remote).profiles.main;
    s.save.profiles[key]=merged;s.local[key]=format.list(merged,s.local[key]||[]);
    link.dirty=!format.same(merged,remote.profiles.main);
    link.lastSync=Date.now();link.direction='Merged';
    commit(s,titles);working=false;return
   }
   if(r.error)return failed(r.error);
   if(operation==='claim'){
    if(!/^[A-Za-z0-9_-]{43}$/.test(r.owner)||r.host!==syncHost||state.owner&&state.owner!==r.owner)throw Error('Account mismatch');
    if(Object.values(state.links).some(link=>link.owner===r.owner)){
     api.profileForget?.(state.active);
     return failed('That Google account is already linked to another profile')
    }
    const s=clone(state),titles=capture(s);
    s.owner=r.owner;s.host=r.host;s.connected=true;s.autoMerge=false;commit(s,titles);
    working=false;answer='Google Drive connected';next=0;toast(answer);if(safe())open();return
   }
   if(operation!=='sync')throw Error('Unknown operation');
   if(checking){preview=single(r.save);checking=working=false;answer='Connected · comparison ready';review();return}
   queued=single(r.save);working=false;apply()
  }catch(e){failed('Sync response could not be accepted. Local saves are safe.')}
 }
 function apply(){
  if(!queued||!safe())return;
  try{
   const s=clone(state),old=capture(s);
   s.save.profiles[s.active]=format.merge(portable(s),queued).profiles.main;
   s.local[s.active]=format.list(s.save.profiles[s.active],old);
   const titles=s.local[s.active];s.lastSync=Date.now();s.direction='Merged';
   commit(s,titles);queued=null;answer='Uploaded and merged';toast(answer);next=Date.now()+300000;
   if(!format.same(old,titles)){myList.profileChanged();render()}
  }catch(e){queued=null;failed('Could not apply cloud save. Local saves are safe.')}
 }
 function disconnect(){
  if(working||queued)return toast('Wait for sync to finish');
  if(!api.profileForget?.(state.active))return toast('Could not disconnect');
  try{const s=clone(state),titles=capture(s);preview=null;s.connected=false;commit(s,titles);answer='Disconnected · lists kept on device';toast(answer);open()}catch(e){failed('Reconnect Google Drive')}
 }
 // Shared launcher menu (controller arrows, OK, Back, mouse).
 function show(rows,note){menu=rows;if(note)menu.note=note;opt=0;dialog()}
 const later=fn=>()=>setTimeout(fn,0);
 function open(){
  if(!state)return toast('Profiles could not be loaded. Existing My List is safe.');
  const p=current(),rows=[[getName(p)+' · Active',()=>{}]];
  for(const [key,other] of Object.entries(state.save.profiles))if(key!==state.active)rows.push(['Switch to '+getName(other),later(()=>confirmSwitch(key))]);
  if(Object.keys(state.save.profiles).length<20)rows.push(['Create profile',later(()=>ask('Profile name','',40,v=>confirmSwitch(id(),v.slice(0,40))))]);
  rows.push(['Rename active profile',later(()=>ask('Profile name',getName(p),40,editName))]);
  if(session)rows.push(['End Watch Together · '+session.name,later(()=>{together();open()})]);
  if(state.connected){
   rows.push([answer||(state.lastSync?(state.direction||'Last synced')+' '+new Date(state.lastSync).toLocaleString():'Google Drive connected'),()=>{}],
    [state.autoMerge?'Sync now · two-way merge':'Compare saves · manual sync',state.autoMerge?later(()=>sync(true)):later(()=>show([['Cancel',later(open)],['Compare',later(compare)]],'No device titles sent. If Drive has no save, Cove creates an empty one.'))],[state.autoMerge?'Stop automatic merges':'Enable automatic merging',later(()=>show([['Cancel',later(open)],[state.autoMerge?'Use manual sync':'Enable two-way merge',later(()=>{
    if(working||queued)return toast('Wait for sync to finish');
    const s=clone(state),titles=capture(s);s.autoMerge=!s.autoMerge;commit(s,titles);open()
   })]],state.autoMerge?'Switch to manual sync?':'Automatically upload and download this profile, including removals? Newer changes win.'))],['Reconnect Google Drive',later(connect)],['Disconnect (keep local lists)',later(disconnect)])
  }else {if(answer)rows.push([answer,()=>{}]);rows.push(['Connect Google Drive',later(connect)])}
  rows.push(['Close',()=>{}]);
  show(rows)
 }
 function start(){if(!state||!api.profileApply)return;try{const s=clone(state),titles=capture(s);if(migrating||!state.initialized||!format.same(state.save,s.save))commit(s,titles)}catch(e){toast('Could not initialize profiles');return}
  setInterval(()=>{apply();review();syncPartner();sync()},15000);
  window.addEventListener('online',()=>{next=0;sync()});
 }
 function visibility(v){visible=v;if(v){apply();review();syncPartner();sync()}}
 return {partners,together,watching:()=>session,open,input,result,touch,start,visibility,name:()=>state?getName(current()):'Home'}
})();
