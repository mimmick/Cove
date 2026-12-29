// The engine on Windows has its own media controls. Cove only reads the name a site gives to what is playing.
(()=>{
 const session=navigator.mediaSession,found=window.MediaSession&&Object.getOwnPropertyDescriptor(MediaSession.prototype,'metadata');
 if(!session||!found?.set)return;
 let port=null,last='';
 function tell(){
  const m=found.get.call(session),title=String(m?.title||'').slice(0,300),album=String(m?.album||'').slice(0,300);
  if(!title||title+'\n'+album===last)return;
  last=title+'\n'+album;
  if(!port){port=browser.runtime.connectNative('covesession');port.onDisconnect.addListener(()=>{port=null;last=''})}
  port.postMessage({title,album})
 }
 Object.defineProperty(MediaSession.prototype,'metadata',{...found,set(v){found.set.call(this,v);try{tell()}catch(_){}}});
 // Coming back to a kept page opens the connection again.
 document.addEventListener('playing',()=>{try{tell()}catch(_){}},true)
})();
