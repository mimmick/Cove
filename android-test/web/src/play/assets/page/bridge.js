// Gives the page scripts shared with the GitHub version the one browser function they use.
// Names of the two app objects are random for every start and removed before the page runs.
const native=window[SHIELD],line=window[LINE];
delete window[SHIELD];delete window[LINE];
const browser={runtime:{connectNative(name){
 const id=Math.random().toString(36).slice(2),heard=[],closed=[];
 let open=true;
 const post=m=>line.postMessage(JSON.stringify({id,...m}));
 const port={
  postMessage(m){if(!open)throw new Error('closed');post({m})},
  disconnect(){if(open){open=false;ports.delete(id);post({bye:true})}},
  onMessage:{addListener:f=>heard.push(f)},
  onDisconnect:{addListener:f=>closed.push(f)}
 };
 ports.set(id,{hear:m=>heard.forEach(f=>f(m)),end(){port.disconnect();closed.forEach(f=>f(port))}});
 post({name,url:location.href});
 return port
}}};
const ports=new Map();
line.onmessage=e=>{const m=JSON.parse(e.data);ports.get(m.id)?.hear(m.m)};
addEventListener('pagehide',()=>{for(const p of [...ports.values()])p.end()});
