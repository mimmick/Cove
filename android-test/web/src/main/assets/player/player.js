// One local preference lookup per top-level document, and labels when the player asks. No media interception.
(()=>{
 let started=false;
 function connect(){
  const port=browser.runtime.connectNative('coveplayer');
  port.onMessage.addListener(message=>{
   if(message.op==='lite'&&!started){started=true;startLite()}
   else if(message.op==='clues')port.postMessage({clues:readClues()})
  })
 }
 connect();
 addEventListener('pageshow',e=>{if(e.persisted)connect()})
})();
