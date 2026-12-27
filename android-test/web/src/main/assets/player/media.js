// Report the real video position when the player changes state. Runs in embedded players too.
// Sends numbers only. There is no timer or timeupdate listener.
(()=>{
 let port=null,video=null;
 function connect(){
  if(port)return port;
  port=browser.runtime.connectNative('covemedia');
  port.onDisconnect.addListener(()=>{port=null});
  port.onMessage.addListener(m=>{
   if(m.op==='clues'){port?.postMessage({clues:readClues()});return}
   if(!video)return;
   if(m.op==='seek'){if(video.seekable.length)video.currentTime=Math.max(0,Math.min(video.duration-1,video.currentTime+m.by));return}
   if(m.op==='pause'||m.op==='toggle'&&!video.paused)video.pause();
   else if(m.op==='play'||m.op==='toggle')Promise.resolve(video.play()).catch(()=>{})
  });
  return port
 }
 function send(message){try{connect().postMessage(message)}catch(e){port=null}}
 function changed(e){
  const v=e.target;
  if(!(v instanceof HTMLVideoElement))return;
  // Adverts and trailers are short, and live streams have no length.
  const episode=v.duration>=90&&v.duration<=172800;
  if(v!==video){
   // A site can restore a late position and stay paused. That still counts before the next episode.
   if(!episode||v.muted||!v.volume||v.paused&&!(v.currentTime>0))return;
   if(video&&video.isConnected&&!video.paused&&video.duration>=v.duration)return;
   video=v
  }else if(e.type==='volumechange')return;
  else if(!episode){video=null;send({end:true});return}
  const play=!v.paused&&!v.ended;
  send({p:v.currentTime,d:v.duration,r:v.playbackRate,play,run:play&&!v.seeking&&v.readyState>2})
 }
 for(const type of ['playing','pause','waiting','seeked','ratechange','durationchange','ended','emptied','volumechange'])
  document.addEventListener(type,changed,true)
})();
