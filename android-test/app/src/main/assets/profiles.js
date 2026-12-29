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
 try{
  const raw=api.profileState?.();
  state=raw?JSON.parse(raw):{device:id(),active:'main',local:{},save:{schema:1,profiles:{}}};
  if(!state.save.profiles.main)state.save.profiles.main={name:[0,'0'.repeat(32),'Home'],titles:{}};
  format.clean(state.save);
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
 function touch(){
  if(!state)return;
  // Stamp at edit time even while disconnected. Do not postpone revisions
  // until reconnect, which would make an older offline edit appear newer.
  try{
   const s=clone(state),titles=capture(s);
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
   s.active=key;s.local[key]=titles;
   commit(s,titles,true);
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
   const parts=value.split('.');
   const code=(parts.length===1?parts[0]:parts.length===2&&parts[0].toLowerCase()===syncHost?parts[1]:'').toUpperCase();
   if(!/^[A-Z2-9]{12}$/.test(code))return toast('Enter the 12-character code from the Cove sign-in page');
   if(state.host&&state.host!==syncHost)return toast('This device is associated with another sync service');
   working=true;answer='Connecting…';
   if(!api.profileCloud?.('claim',syncHost,JSON.stringify({code,owner:state.owner||''})))failed('Could not start sign-in')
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
 function failed(message){working=false;answer=message||'Offline · local saves are safe';next=Date.now()+300000;toast(answer)}
 function safe(){return visible&&tab!==7&&!menu&&!editor&&!editLook&&!studio&&banner<0}
 function sync(force=false){
  if(!state||!state.connected||working||queued||!safe()||!force&&Date.now()<next)return;
  if(state.host!==syncHost){if(force)toast('This device is associated with another sync service');return}
  if(!navigator.onLine){if(force)toast('Offline · local saves are safe');return}
  try{
   const s=clone(state),titles=capture(s);commit(s,titles);
   working=true;answer='Syncing…';next=Date.now()+300000;
   if(!api.profileCloud?.('sync',s.host,JSON.stringify({owner:s.owner,save:s.save})))failed('Could not start sync')
  }catch(e){failed('Local save could not be prepared')}
 }
 function result(operation,raw){
  try{
   const r=typeof raw==='string'?JSON.parse(raw):raw;
   if(r.error)return failed(r.error);
   if(operation==='claim'){
    if(!/^[A-Za-z0-9_-]{43}$/.test(r.owner)||r.host!==syncHost||state.owner&&state.owner!==r.owner)throw Error('Account mismatch');
    const s=clone(state),titles=capture(s);
    s.owner=r.owner;s.host=r.host;s.connected=true;commit(s,titles);
    working=false;answer='Google Drive connected';next=0;toast(answer);return
   }
   if(operation!=='sync')throw Error('Unknown operation');
   queued=format.clean(r.save);working=false;apply()
  }catch(e){failed('Sync response could not be accepted. Local saves are safe.')}
 }
 function apply(){
  if(!queued||!safe())return;
  try{
   const s=clone(state),old=capture(s);
   s.save=format.merge(s.save,queued);
   for(const [key,p] of Object.entries(s.save.profiles)){
    s.local[key]=format.list(p,s.local[key]||[])
   }
   const titles=s.local[s.active];s.lastSync=Date.now();
   commit(s,titles);queued=null;answer='Synced';next=Date.now()+300000;
   if(!format.same(old,titles)){myList.profileChanged();render()}
  }catch(e){queued=null;failed('Could not apply cloud save. Local saves are safe.')}
 }
 function disconnect(){
  if(working||queued)return toast('Wait for sync to finish');
  if(!api.profileForget?.())return toast('Could not disconnect');
  try{const s=clone(state),titles=capture(s);s.connected=false;commit(s,titles);answer='Disconnected · lists kept on device';toast(answer);open()}catch(e){failed('Reconnect Google Drive')}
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
  if(state.connected){
   rows.push([answer||(state.lastSync?'Last synced '+new Date(state.lastSync).toLocaleString():'Google Drive connected'),()=>{}],
    ['Sync now',later(()=>{next=0;sync(true)})],['Reconnect Google Drive',later(connect)],['Disconnect (keep local lists)',later(disconnect)])
  }else rows.push(['Connect Google Drive',later(connect)]);
  rows.push(['Close',()=>{}]);
  show(rows)
 }
 function start(){if(!state||!api.profileApply)return;try{const s=clone(state),titles=capture(s);if(!state.initialized||!format.same(state.save,s.save))commit(s,titles)}catch(e){toast('Could not initialize profiles');return}
  setInterval(()=>{apply();sync()},15000);
  window.addEventListener('online',()=>{next=0;sync()});
 }
 function visibility(v){visible=v;if(v){apply();sync()}}
 return {open,input,result,touch,start,visibility,name:()=>state?getName(current()):'Home'}
})();
