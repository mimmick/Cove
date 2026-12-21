// One local preference lookup per top-level document. No media interception.
(()=>{
 const port=browser.runtime.connectNative('coveplayer');
 port.onMessage.addListener(message=>{
  port.disconnect();
  if(message.op==='lite')startLite();
 });
})();
