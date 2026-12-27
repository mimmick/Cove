// Runs the Google Play version's page scripts in Chromium: the bridge, ad blocking helpers, media controls and dropdowns. Needs Playwright.
const {chromium}=require('playwright'),fs=require('fs'),assert=require('assert'),http=require('http');
const read=f=>fs.readFileSync(__dirname+'/web/src/'+f,'utf8')+'\n';
const script=info=>`(()=>{
 const said=window.top.said=window.top.said||[];
 window.B={pressed:()=>${info.pressed!==false}||!!window.top.pressed,page:()=>${JSON.stringify(JSON.stringify(info))},named:q=>{const v=JSON.parse(q);return (v.classes.includes('banner')?'.banner{display:none!important}':'')+(v.ids.includes('promo')?'#promo{display:none!important}':'')}};
 window.L={postMessage(t){const m=JSON.parse(t);said.push(m);(window.top.lines=window.top.lines||{})[m.name||m.id]=[this,m.id]}};
 const SHIELD='B',LINE='L';
 ${read('play/assets/page/bridge.js')+read('play/assets/page/shield.js')+read('play/assets/page/session.js')+read('main/assets/player/clues.js')+read('main/assets/player/media.js')}
 if(window===top){${read('main/assets/player/feed.js')+read('main/assets/player/player.js')}}
})();`;
const base={css:'.ad{display:none!important}\n:bad(x){display:none!important}\n.late{display:none!important}',rules:[],run:[],except:[],generic:true};
(async()=>{
 // A tiny WAV, so that a real media element plays.
 const wav=(()=>{const n=8000*120,b=Buffer.alloc(44+n,128);b.write('RIFF',0);b.writeUInt32LE(36+n,4);b.write('WAVEfmt ',8);b.writeUInt32LE(16,16);b.writeUInt16LE(1,20);b.writeUInt16LE(1,22);b.writeUInt32LE(8000,24);b.writeUInt32LE(8000,28);b.writeUInt16LE(1,32);b.writeUInt16LE(8,34);b.write('data',36);b.writeUInt32LE(n,40);return b})();
 let body='',head={};
 const server=http.createServer((q,r)=>{
  if(q.url.startsWith('/data')){r.setHeader('content-type','application/json');r.end('{"ads":[1],"keep":{"ad":1,"x":2},"list":[{"ad":1},{"v":2}]}');return}
  if(q.url==='/a.wav'){r.setHeader('content-type','audio/wav');r.setHeader('accept-ranges','bytes');const m=/bytes=(\d+)-(\d*)/.exec(q.headers.range||'');if(m){const a=+m[1],z=m[2]?+m[2]:wav.length-1;r.statusCode=206;r.setHeader('content-range',`bytes ${a}-${z}/${wav.length}`);r.end(wav.subarray(a,z+1))}else r.end(wav);return}
  for(const k in head)r.setHeader(k,head[k]);
  r.setHeader('content-type','text/html');r.end('<!DOCTYPE html>'+body)
 }).listen(0);
 const at='http://localhost:'+server.address().port+'/';
 const browser=await chromium.launch({args:['--autoplay-policy=no-user-gesture-required']});
 let count=0;
 async function page(html,info,test,headers={}){
  body=html;head=headers;
  const p=await browser.newPage(),errors=[];
  p.on('pageerror',e=>errors.push(String(e)));
  await p.addInitScript(script({...base,...info}));
  await p.goto(at);await test(p,errors);await p.close();count++
 }
 const shown=(p,s)=>p.$eval(s,e=>getComputedStyle(e).display!=='none');
 // Hiding, also under a strict content policy and for elements that arrive later.
 await page('<div class=ad>1</div><div class=late>2</div><div class=banner>3</div><div id=promo>4</div><p class=ok>5</p>',{},async(p,errors)=>{
  await p.waitForTimeout(400);
  for(const s of ['.ad','.late','.banner','#promo'])assert(!await shown(p,s),s);
  assert(await shown(p,'.ok'));
  assert.deepEqual(await p.evaluate(()=>[typeof window.B,typeof window.L]),['undefined','undefined']);
  assert.deepEqual(errors,[])
 },{'content-security-policy':"default-src 'self'"});
 await page('<div id=x></div>',{},async p=>{
  await p.evaluate(()=>{document.adoptedStyleSheets=[];document.querySelector('#x').innerHTML='<b class=banner>a</b><b class=ad>b</b>'});
  await p.waitForTimeout(500);assert(!await shown(p,'.banner'));assert(!await shown(p,'.ad'))
 });
 // Rules that need a script.
 const step=(type,arg)=>({type,arg});
 await page('<div class=c><i>Sponsored</i></div><div class=c id=keep><i>News</i></div><p class=r>x</p><a class="q z" onclick=1>l</a>',{rules:[
  {selector:[step('css-selector','.c i'),step('has-text','Sponsored'),step('upward','1')]},
  {selector:[step('css-selector','.r')],action:step('remove')},
  {selector:[step('css-selector','.q')],action:step('remove-class','z')},
  {selector:[step('css-selector','.q')],action:step('remove-attr','onclick')}]},async p=>{
  await p.waitForTimeout(400);
  assert(!await shown(p,'.c'));assert(await shown(p,'#keep'));
  assert.deepEqual(await p.evaluate(()=>[!!document.querySelector('.r'),document.querySelector('.q').className,document.querySelector('.q').hasAttribute('onclick')]),[false,'q',false])
 });
 // Helpers. Each row: calls, page script, expected value of window.out.
 const run=[
  [[['set_constant',['a.b.c','true']]],'window.a={b:{}};a.b.c=false;out=a.b.c',true],
  [[['set_constant',['q.r','noopFunc']]],'window.q={r(){out=1}};out=0;q.r()',0],
  [[['set_constant',['z.one','1']],['set_constant',['z.two','2']]],'window.z={one:5,two:6};out=z.one+z.two',3],
  [[['abort_on_property_read',['adBlock']]],'try{adBlock;out=1}catch(e){out=e.name}','ReferenceError'],
  [[['abort_on_property_write',['popup']]],'try{window.popup=1;out=1}catch(e){out=e.name}','ReferenceError'],
  [[['abort_current_script',['Math.random','showAds']]],'out="stopped";</script><script>/*showAds*/Math.random();out="ran"</script><script>Math.random()',"stopped"],
  [[['prevent_timeout',['/popunder/','50']]],'out=0;setTimeout(()=>{/*popunder*/out+=1},50);setTimeout(()=>{out+=10},50)',10],
  [[['prevent_timeout',['!fine']]],'out=0;setTimeout(()=>{out+=1},5);setTimeout(()=>{/*fine*/out+=10},5)',10],
  [[['faster_timeout',['count','20000','0.001']]],'out=0;setTimeout(()=>{/*count*/out=1},20000)',1],
  [[['prevent_listener',['click','ads']]],'out=0;document.addEventListener("click",()=>{/*ads*/out+=1});document.addEventListener("click",()=>{out+=10});document.dispatchEvent(new Event("click"))',10],
  [[['prevent_window_open',[]]],'out=window.open("https://x.example")',null],
  [[['prevent_window_open',['!keep']]],'out=window.open("https://x.example/")',null],
  [[['prevent_fetch',['/data']]],'fetch("/data").then(r=>r.text()).then(t=>out="["+t+"]")','[]'],
  [[['prevent_xhr',['/data method:GET']]],'const x=new XMLHttpRequest();x.onload=()=>out=x.status+x.responseText+"!";x.open("GET","/data");x.send()','200!'],
  [[['json_prune',['ads keep.ad list.[-].ad']]],'out=JSON.stringify(JSON.parse(\'{"ads":[1],"keep":{"ad":1,"x":2},"list":[{"ad":1},{"v":2}]}\'))','{"keep":{"x":2},"list":[{"v":2}]}'],
  [[['json_prune',['ads','missing']]],'out=JSON.stringify(JSON.parse(\'{"ads":1}\'))','{"ads":1}'],
  [[['json_prune_fetch',['ads list','','propsToMatch','/data']]],'fetch("/data").then(r=>r.json()).then(o=>out=JSON.stringify(o))','{"keep":{"ad":1,"x":2}}'],
  [[['json_prune_xhr',['ads list','','propsToMatch','url:/data']]],'const x=new XMLHttpRequest();x.onload=()=>out=x.responseText;x.open("GET","/data");x.send()','{"keep":{"ad":1,"x":2}}'],
  [[['json_prune_xhr',['ads list','','propsToMatch','/data']]],'const x=new XMLHttpRequest();x.responseType="json";x.onload=()=>out=JSON.stringify(x.response);x.open("GET","/data");x.send()','{"keep":{"ad":1,"x":2}}'],
  [[['replace_fetch',['"ads"','"no_ads"','data?']]],'fetch("/data?1").then(r=>r.text()).then(t=>out=t.slice(0,11))','{"no_ads":['],
  [[['replace_xhr',['/"ads".*?\\],/','','/data']]],'const x=new XMLHttpRequest();x.onload=()=>out=x.responseText.slice(0,8);x.open("GET","/data");x.send()','{"keep":'],
  [[['remove_node_text',['script','loadAds']]],'out=0;</script><script>/*loadAds*/out=1</script><script>',0],
  [[['replace_node_text',['script','one','two']]],'</script><script>out="one"</script><script>','two'],
  [[['set_cookie',['consent','true']]],'out=document.cookie.includes("consent=true")',true],
  [[['set_local',['seen','true']]],'out=localStorage.seen','true'],
  [[['remove_cookie',['/^track/']]],'document.cookie="track1=5";dispatchEvent(new Event("beforeunload"));out=document.cookie.includes("track1")',false],
  [[['no_such_helper',[]],['set_constant',['ok','true']]],'out=ok',true]
 ];
 for(const [calls,code,want] of run)await page('<script>var out;'+code+'</script>',{run:calls},async(p,errors)=>{
  let got;for(let i=0;i<30;i++){got=await p.evaluate(()=>window.out);if(got===want)break;await p.waitForTimeout(20)}
  await p.waitForTimeout(60);got=await p.evaluate(()=>window.out);
  assert.deepEqual(got,want,JSON.stringify(calls));assert.deepEqual(errors,[],JSON.stringify(calls))
 });
 // Class names that a site changes, and frames.
 await page('<body class="noscroll x"><button disabled>b</button>',{run:[['remove_class',['noscroll','body']],['remove_attr',['disabled','button']]]},async p=>{
  await p.waitForTimeout(250);assert.equal(await p.evaluate(()=>document.body.className+document.querySelector('button').disabled),'xfalse')
 });
 // Media controls.
 const said=p=>p.evaluate(()=>window.said.filter(m=>m.m&&m.m.t).map(m=>m.m));
 const tell=(p,m)=>p.evaluate(m=>{const [l,id]=window.lines.covesession;l.onmessage({data:JSON.stringify({id,m})})},m);
 await page('<audio src=a.wav></audio>',{},async p=>{
  await p.evaluate(async()=>{
   navigator.mediaSession.metadata=new MediaMetadata({title:'Pilot',album:'Show'});
   navigator.mediaSession.setActionHandler('nexttrack',()=>{window.went=1});
   await document.querySelector('audio').play()
  });
  await p.waitForTimeout(200);
  let list=await said(p);
  assert(list.some(m=>m.t==='name'&&m.title==='Pilot'&&m.album==='Show'));assert(list.some(m=>m.t==='play'));
  assert(list.some(m=>m.t==='position'&&m.d===120));
  await tell(p,{op:'forward'});await p.waitForTimeout(100);assert(await p.evaluate(()=>document.querySelector('audio').currentTime)>=10);
  await tell(p,{op:'next'});assert.equal(await p.evaluate(()=>window.went),1);
  await tell(p,{op:'pause'});await p.waitForTimeout(100);assert.equal((await said(p)).filter(m=>m.t==='pause'||m.t==='play').at(-1).t,'pause');
  await tell(p,{op:'play'});await p.waitForTimeout(100);assert.equal((await said(p)).filter(m=>m.t==='pause'||m.t==='play').at(-1).t,'play')
 });
 // An audio element that is never put in the page, and a muted one that must not count.
 await page('<audio src=a.wav muted id=m></audio>',{},async p=>{
  await p.evaluate(()=>document.querySelector('#m').play());await p.waitForTimeout(100);assert.deepEqual(await said(p),[]);
  await p.evaluate(()=>{window.kept=new Audio('a.wav');return kept.play()});await p.waitForTimeout(150);
  assert((await said(p)).some(m=>m.t==='play'))
 });
 // Sound waits for one press anywhere on the site. Muted video does not.
 await page('<audio src=a.wav autoplay id=a></audio><audio src=a.wav id=b></audio><audio src=a.wav muted autoplay id=c></audio>',{pressed:false},async p=>{
  await p.waitForTimeout(400);
  // Through CDP, because evaluate() counts as a press.
  const cdp=await p.context().newCDPSession(p),ask=async e=>(await cdp.send('Runtime.evaluate',{expression:e,awaitPromise:true})).result.value;
  assert.equal(await ask('b.play().then(()=>"plays",e=>e.name)'),'NotAllowedError');
  const going=()=>ask("Array.from(document.querySelectorAll('audio'),v=>!v.paused).join()");
  assert.equal(await going(),'false,false,true');
  await ask('c.muted=false');await p.waitForTimeout(200);assert.equal(await going(),'false,false,false');
  await ask('window.pressed=1');assert.equal(await ask('b.play().then(()=>"plays",e=>e.name)'),'plays')
 });
 // Dropdowns go to Cove, and the answer reaches the site.
 await page('<label for=s>Season</label><select id=s><option>One<option selected>Two<optgroup label=g disabled><option>Three</optgroup></select><select id=m multiple size=3><option selected>a<option>b<option>c</select>',{},async p=>{
  await p.evaluate(()=>{window.heard=[];for(const s of document.querySelectorAll('select'))for(const t of ['input','change'])s.addEventListener(t,()=>heard.push(s.id+t))});
  await p.mouse.click(...await p.$eval('#s',e=>{const r=e.getBoundingClientRect();return [r.x+5,r.y+5]}));
  let m=(await said(p)).at(-1);assert.equal(m.t,'choice');assert.equal(m.title,'Season');
  assert.deepEqual(m.options,[{text:'One',on:false,off:false},{text:'Two',on:true,off:false},{text:'Three',on:false,off:true}]);
  await tell(p,{op:'chosen',at:[0]});assert.equal(await p.$eval('#s',e=>e.value),'One');
  await p.mouse.click(...await p.$eval('#m',e=>{const r=e.getBoundingClientRect();return [r.x+5,r.y+5]}));
  assert((await said(p)).at(-1).multiple);
  await tell(p,{op:'chosen',at:[1,2]});assert.deepEqual(await p.$eval('#m',e=>Array.from(e.selectedOptions,o=>o.value)),['b','c']);
  assert.deepEqual(await p.evaluate(()=>heard),['sinput','schange','minput','mchange'])
 });
 // Leaving a page closes its lines.
 await page('<audio src=a.wav></audio>',{},async p=>{
  await p.evaluate(()=>document.querySelector('audio').play());await p.waitForTimeout(100);
  await p.evaluate(()=>dispatchEvent(new Event('pagehide')));
  assert((await p.evaluate(()=>said.filter(m=>m.bye).length))>=2)
 });
 await browser.close();server.close();console.log(count+' page script checks passed')
})().catch(e=>{console.error(e);process.exit(1)});
