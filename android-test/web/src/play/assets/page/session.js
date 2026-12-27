// Android's web engine has no media controls of its own. This tells Cove what plays and answers its buttons,
// and gives sites the standard way to name a video and offer the next one. It also hands dropdowns to Cove.
(()=>{
 let port=null,main=null,active=false,playing=false,named=null,position=null;
 const actions=new Map(),known=new WeakSet();
 function send(m){
  if(!port){
   port=browser.runtime.connectNative('covesession');
   port.onDisconnect.addListener(()=>{port=null;active=playing=false;main=null});
   port.onMessage.addListener(command)
  }
  port.postMessage(m)
 }
 function command(m){
  if(m.op==='chosen'){choose(m.at);return}
  const own=actions.get({forward:'seekforward',back:'seekbackward',next:'nexttrack',previous:'previoustrack'}[m.op]||m.op);
  if(own){try{own({action:m.op==='forward'?'seekforward':m.op==='back'?'seekbackward':m.op,seekOffset:10})}catch(_){}return}
  if(!main)return;
  if(m.op==='play')Promise.resolve(main.play()).catch(()=>{});
  else if(m.op==='pause')main.pause();
  else if(m.op==='forward'||m.op==='back'){
   if(main.seekable.length)main.currentTime=Math.max(0,Math.min((main.duration||0)-1,main.currentTime+(m.op==='back'?-10:10)))
  }
 }
 const audible=v=>!v.muted&&v.volume>0&&!v.srcObject;
 function where(){
  const p=position||{p:main.currentTime,d:Number.isFinite(main.duration)?main.duration:0,r:main.playbackRate};
  send({t:'position',...p})
 }
 function changed(e){
  const v=e.target;
  if(!(v instanceof HTMLMediaElement))return;
  if(v!==main){
   if(v.paused||!audible(v)||e.type==='pause')return;
   // A short sound does not take over from the video that is playing.
   if(main&&main.isConnected&&!main.paused&&main.duration>v.duration)return;
   main=v
  }
  if(e.type==='emptied'||e.type==='ended'&&!v.loop){
   playing=false;send({t:'pause'});
   if(e.type==='emptied'){active=false;main=null;position=null;send({t:'stop'})}
   return
  }
  const now=!v.paused&&!v.ended;
  if(now&&!active){active=true;if(named)send(named)}
  if(now!==playing){playing=now;send({t:now?'play':'pause'})}
  if(active)where()
 }
 const kinds=['playing','pause','seeked','ratechange','durationchange','ended','emptied','volumechange'];
 for(const type of kinds)document.addEventListener(type,changed,true);
 // Sound waits for a press, and one press is enough for the whole site, as in the GitHub version.
 // Android's own rule wants a new press for every video, and going full screen uses a press up.
 const pressed=()=>!!navigator.userActivation?.hasBeenActive||native.pressed();
 const loud=v=>!v.muted&&v.volume>0;
 const quiet=new WeakSet();
 for(const type of ['loadstart','loadedmetadata'])document.addEventListener(type,e=>{
  const v=e.target;
  if(v instanceof HTMLMediaElement&&v.autoplay&&loud(v)&&!pressed())v.autoplay=false
 },true);
 document.addEventListener('play',e=>{if(e.target instanceof HTMLMediaElement&&!loud(e.target)&&!pressed())quiet.add(e.target)},true);
 document.addEventListener('volumechange',e=>{
  const v=e.target;
  if(!quiet.has(v)||!loud(v))return;
  quiet.delete(v);if(!pressed())v.pause()
 },true);
 // Some players never put their audio element in the page.
 HTMLMediaElement.prototype.play=new Proxy(HTMLMediaElement.prototype.play,{apply(f,v,args){
  if(v instanceof HTMLMediaElement&&loud(v)&&!pressed())return Promise.reject(new DOMException("play() failed because the user didn't interact with the document first.",'NotAllowedError'));
  if(v instanceof HTMLMediaElement&&!v.isConnected&&!known.has(v)){known.add(v);for(const type of kinds)v.addEventListener(type,e=>{if(!v.isConnected)changed(e)})}
  return Reflect.apply(f,v,args)
 }});
 class MediaMetadata{constructor(o={}){this.title=String(o.title||'');this.artist=String(o.artist||'');this.album=String(o.album||'');this.artwork=Array.from(o.artwork||[])}}
 let metadata=null,state='none';
 const session={
  get metadata(){return metadata},
  set metadata(v){metadata=v;named={t:'name',title:v?v.title:'',album:v?v.album:''};if(active)send(named)},
  get playbackState(){return state},set playbackState(v){state=v},
  setActionHandler(name,f){if(typeof f==='function')actions.set(name,f);else actions.delete(name)},
  setPositionState(s){position=s&&s.duration>0?{p:s.position||0,d:Number.isFinite(s.duration)?s.duration:0,r:s.playbackRate||1}:null;if(active&&main)where()},
  setMicrophoneActive(){},setCameraActive(){}
 };
 try{
  Object.defineProperty(navigator,'mediaSession',{value:session,configurable:true,enumerable:true});
  Object.defineProperty(window,'MediaMetadata',{value:MediaMetadata,configurable:true,writable:true})
 }catch(_){}

 // Cove draws the list, so that it answers to every remote and controller.
 let list=null;
 document.addEventListener('mousedown',e=>{
  const s=e.composedPath()[0]?.closest?.('select');
  if(!s||s.disabled||!e.isTrusted||e.button)return;
  e.preventDefault();s.focus({preventScroll:true});list=s;
  send({t:'choice',multiple:s.multiple,title:(s.labels?.[0]?.textContent||s.getAttribute('aria-label')||'').replace(/\s+/g,' ').trim().slice(0,80),
   options:Array.from(s.options).slice(0,2000).map(o=>({text:(o.label||o.text).slice(0,200),on:o.selected,off:o.disabled||!!o.parentElement?.disabled||o.hidden}))})
 },true);
 function choose(at){
  const s=list;list=null;
  if(!s||!s.isConnected)return;
  const before=Array.from(s.options,o=>o.selected).join();
  if(s.multiple)Array.from(s.options).forEach((o,i)=>{o.selected=at.includes(i)});else s.selectedIndex=at[0];
  if(Array.from(s.options,o=>o.selected).join()===before)return;
  for(const type of ['input','change'])s.dispatchEvent(new Event(type,{bubbles:true,composed:type==='input'}))
 }
})();
