'use strict'
const {app,BrowserWindow,View,WebContentsView,ipcMain,shell,session,safeStorage,dialog}=require('electron')
const fs=require('node:fs'),path=require('node:path'),os=require('node:os')
const local=f=>path.join(__dirname,f)
const test=process.argv.includes('--smoke')
let solo=process.argv.includes('--player')
const data=test?fs.mkdtempSync(path.join(os.tmpdir(),'cove-test-')):path.join(app.getPath('appData'),'Cove-SteamOS')
fs.mkdirSync(data,{recursive:true,mode:0o700})
app.setPath('userData',data)
const file=path.join(data,'state.json'),cloud='https://cove-sync.the-lineup.workers.dev'
let db=fs.existsSync(file)?JSON.parse(fs.readFileSync(file,'utf8')):{}
function save(change){
 const next={...db,...change}
 fs.writeFileSync(file+'.tmp',JSON.stringify(next),{mode:0o600,flush:true})
 fs.renameSync(file+'.tmp',file)
 db=next
 return true
}
function web(s){
 try{const u=new URL(s);return ['https:','http:'].includes(u.protocol)&&!u.username&&!u.password}catch{return false}
}
function scan(root=path.join(os.homedir(),'.local/share/Steam')){
 const seen=new Map()
 const read=p=>{try{return fs.readFileSync(p,'utf8')}catch{return ''}}
 const list=p=>{try{return fs.readdirSync(p)}catch{return []}}
 const libs=[root,...Array.from(read(path.join(root,'steamapps/libraryfolders.vdf')).matchAll(/"path"\s+"([^"]+)"/ig),m=>m[1])]
 const cache=path.join(root,'appcache/librarycache')
 for(const lib of new Set(libs)){
  const dir=path.join(lib,'steamapps')
  for(const f of list(dir)){
   const id=f.match(/^appmanifest_(\d+)\.acf$/)?.[1]
   if(!id||seen.has(id))continue
   const acf=read(path.join(dir,f)),name=acf.match(/"name"\s+"([^"]+)"/i)?.[1]
   if(!name||/^(Proton\b|Steam Linux Runtime|Steamworks Common|SteamVR)/i.test(name))continue
   const sub=path.join(cache,id)
   const bases=[path.join(cache,id+'_'),sub+'/',...list(sub).map(x=>path.join(sub,x)+'/')]
   let icon=''
   outer:for(const file of ['header.jpg','library_header.jpg','header.png','library_hero.jpg']){
    for(const base of bases){
     try{const p=base+file,stat=fs.statSync(p)
      if(stat.isFile()&&stat.size<2500000){icon='art://steam/'+id;images.set(id,p);break outer}
     }catch{}
    }
   }
   seen.set(id,{id:'steam:'+id,name,game:true,storeGame:true,wide:!!icon,icon})
  }
 }
 return [{id:'tv.cove.player',name:'Cove Player',wide:true,icon:'player.webp'},...seen.values()]
}
const images=new Map()
let appsRev=1,overlay=false,shield,nightTimer
const version=require('./package.json').version
let restarting=false
function notice(name,...args){
 if(page){
  if(name==='toast')cmd('error',args[0])
  else if(name==='progress'&&args[0])cmd('error',args[1]===101?'Installing '+args[0]+'…':args[0]+' · '+args[1]+'%')
  else if(name==='appsChanged')home(name,...args)
 }else home(name,...args)
}
async function restart(stage){
 if(test||busy)throw Error('Wait for profile sync to finish and try again.')
 const helper=require('node:child_process').spawn('/bin/bash',['swap.sh',String(process.pid),page?'CovePlayer':'Cove'],{
  cwd:stage,detached:true,stdio:'ignore',env:{...process.env,HOME:os.homedir()}
 })
 await require('node:events').once(helper,'spawn')
 helper.unref()
 restarting=true
 setImmediate(()=>app.quit())
}
const lineup=require('./lineup')(test?data:os.homedir(),notice,()=>win,()=>rescan(true),version,restart)
async function checkUpdates(player,gameOnly){
 const target=player?bar?.webContents:win.webContents
 try{tell(target,'updates',gameOnly,await lineup.check())}
 catch(e){tell(target,'updates',gameOnly,[],e.message==='fetch failed'?'Unable to connect. Check your network and retry.':e.message)}
}
function rescan(force=false){
 const rows=lineup.tiles()
 if(!force&&rows.every(g=>apps.some(t=>t.id===g.id&&t.get===g.get)))return
 apps=apps.filter(t=>!rows.some(g=>g.id===t.id)).concat(rows)
 if(force){appsRev++;home('appsChanged')}
 else if(win){appsRev++;home('appsChanged')}
}
function night(){
 clearTimeout(nightTimer)
 if(!page)return
 const {mode,start,end,strength}=nightState(),d=new Date(),m=d.getHours()*60+d.getMinutes()
 const on=mode===1||mode===2&&(start>end?m>=start||m<end:m>=start&&m<end)
 const amount=on?Math.min(1,Math.max(0,Number(strength)/100)):0
 const w=page.webContents
 if(w.tint)w.removeInsertedCSS(w.tint).catch(()=>{})
 w.tint=null
 if(amount)w.insertCSS('html{filter:sepia('+amount*.72+') saturate(1.2)!important}').then(k=>w.tint=k).catch(()=>{})
 if(mode===2)nightTimer=setTimeout(night,60000-d.getSeconds()*1000)
}
function nightState(){return db.night||{mode:0,start:1260,end:420,strength:40}}

let win,bar,page,apps,extra=0,hidden=false,start,source,focus,rev=1
const prefs={sandbox:true,contextIsolation:true,nodeIntegration:false,webSecurity:true}
const trusted={...prefs,preload:local('preload.js')}
const tell=(wc,...args)=>{if(wc&&!wc.isDestroyed())wc.send('message',...args)}
const home=(...a)=>tell(win.webContents,...a)
const cmd=(...a)=>tell(bar?.webContents,...a)
const homepage=()=>db.homepage||'https://fmhy.net/'
function protect(w){
 w.on('will-navigate',e=>e.preventDefault())
 w.setWindowOpenHandler(()=>({action:'deny'}))
 w.on('will-attach-webview',e=>e.preventDefault())
}
let pointer,hideMouse,cx,cy
function hidePointer(){
 clearTimeout(hideMouse)
 pointer?.setVisible(false)
}
function moveMouse(dx,dy,click=false,scroll=0){
 if(!page||extra||!win.isFocused()&&!test)return
 const bounds=page.getBounds(),w=page.webContents
 cx=Math.max(0,Math.min(bounds.width-1,cx+dx))
 cy=Math.max(0,Math.min(bounds.height-1,cy+dy))
 const x=Math.round(cx),y=Math.round(cy)
 const onArrow=hidden&&y<27&&Math.abs(x-bounds.width/2)<37
 if(onArrow&&click||!hidden&&y===0&&dy<0){showBar();return}
 pointer.setBounds({x:x-5,y:y+bounds.y-5,width:12,height:12})
 pointer.setVisible(true);clearTimeout(hideMouse);hideMouse=setTimeout(hidePointer,2300)
 if(onArrow)return
 if(scroll)w.sendInputEvent({type:'mouseWheel',x,y,deltaX:0,deltaY:scroll})
 else if(click){
  w.focus()
  for(const type of ['mouseDown','mouseUp'])w.sendInputEvent({type,x,y,button:'left',clickCount:1})
 }else if(dx||dy)w.sendInputEvent({type:'mouseMove',x,y})
}
function layout(){
 if(!bar)return
 const [width,height]=win.getContentSize(),h=Math.min(height,58+extra)
 bar.setBounds(hidden?{x:Math.floor((width-74)/2),y:0,width:74,height:27}:{x:0,y:0,width,height:h})
 const y=overlay?0:h
 page.setBounds({x:0,y,width,height:Math.max(1,height-y)})
 cmd('overlay',overlay,!hidden)
}
function full(on){
 hidePointer();overlay=hidden=on;extra=0;layout();page.webContents.focus()
}
function paint(){
 if(!page)return
 const w=page.webContents,url=w.getURL(),hist=w.navigationHistory
 cmd('paint',{blocker:!shield.state().on?'Off':shield.state().open?'Allowed':'On',url:web(url)?url:'',edit:url,title:w.getTitle(),source:!!source,back:hist.canGoBack(),forward:hist.canGoForward(),tracked:!!focus?.season,...focus})
}
function closePlayer(){
 if(!page)return
 hidePointer();win.contentView.removeChildView(pointer);pointer=null
 for(const v of [bar,page]){win.contentView.removeChildView(v);v.webContents.close({waitForBeforeUnload:false})}
 clearTimeout(nightTimer);page=bar=null
 if(solo){win.close();return}
 win.webContents.focus();home('resume')
}
function showBar(){
 hidePointer();hidden=false;layout();bar.webContents.focus();cmd('select')
}
function play(url,id='',track=null){
 if(!web(url)||page)return
 source=id;focus=track;start=url;extra=0;hidden=overlay=false
 home('pause')
 page=new WebContentsView({webPreferences:{...prefs,partition:'persist:player'}})
 bar=new WebContentsView({webPreferences:trusted})
 protect(bar.webContents)
 const w=page.webContents
 for(const event of ['will-navigate','will-redirect'])w.on(event,(e,u)=>{if(!web(u))e.preventDefault()})
 w.setWindowOpenHandler(({url,disposition})=>{
  if(web(url)&&disposition==='foreground-tab')setImmediate(()=>{if(!w.isDestroyed())w.loadURL(url).catch(()=>{})})
  return {action:'deny'}
 })
 for(const event of ['did-navigate','did-navigate-in-page','page-title-updated','did-stop-loading'])w.on(event,paint)
 w.on('did-fail-load',(_,code,msg,u,main)=>{if(main&&code!==-3)cmd('error','Page could not load. '+msg)})
 
 w.on('did-finish-load',night)
 if(!test)shield.update()
 w.on('enter-html-full-screen',()=>full(true))
 w.on('leave-html-full-screen',()=>full(false))
 for(const wc of [w,bar.webContents])wc.on('before-input-event',(e,k)=>{
  if(k.type!=='keyDown'||!page)return
  if(k.key==='F11'){e.preventDefault();full(!overlay)}
  else if(wc===w&&k.control&&k.key.toLowerCase()==='w'){e.preventDefault();closePlayer()}
  else if(k.key==='F6'||k.control&&k.key==='l'){e.preventDefault();showBar();if(k.control)cmd('address')}
  else if(k.key==='Escape'&&wc===w){if(overlay)full(false);else if(w.navigationHistory.canGoBack())w.navigationHistory.goBack();else closePlayer()}
  else if(k.alt&&k.key==='ArrowLeft')w.navigationHistory.goBack()
 })
 win.contentView.addChildView(page);win.contentView.addChildView(bar)
 pointer=new View();pointer.setBackgroundColor('#78ffe3');pointer.setBorderRadius(6);pointer.setVisible(false)
 win.contentView.addChildView(pointer);layout()
 cx=page.getBounds().width/2;cy=page.getBounds().height/2
 bar.webContents.loadFile(local('bar.html')).then(paint)
 w.loadURL(url).catch(()=>{});w.focus()
}
async function get(url,limit){
 const r=await fetch(url,{signal:AbortSignal.timeout(14000)})
 if(!r.ok)throw Error()
 let size=0,parts=[]
 for await(const part of r.body){size+=part.length;if(size>limit)throw Error();parts.push(part)}
 return Buffer.concat(parts)
}
async function catalog(op,[ticket,kind,id,q]){
 let value=''
 try{
  const valid=s=>/^tt\d{5,12}$/.test(s)
  if(op==='listImage'&&valid(kind)){
   const pic=await get('https://images.metahub.space/'+(id?'background/medium/':'poster/small/')+kind+'/img',2500000)
   value=pic.toString('base64')
  }else if(op==='listFetch'&&['movie','series'].includes(kind)&&(!id||valid(id))){
   const route=id?'meta/'+kind+'/'+id:'catalog/'+kind+'/top/search='+encodeURIComponent(q.slice(0,100))
   const r=JSON.parse(await get('https://v3-cinemeta.strem.io/'+route+'.json',3500000))
   const basic=m=>({id:m.imdb_id||m.id,name:m.name,type:kind,year:String(m.releaseInfo||'')})
   if(!id)value=JSON.stringify(r.metas.map(basic).filter(t=>valid(t.id)&&t.name).slice(0,25))
   else{
    const m=r.meta,t={...basic(m),id,description:m.description||'',runtime:m.runtime||'',seasons:{},episodeNames:{},minutes:{},status:m.status||''}
    for(const v of m.videos||[]){
     const s=+v.season,n=+v.episode
     if(!(s>0&&n>0&&s<1000&&n<10000))continue
     t.seasons[s]=Math.max(n,t.seasons[s]||0);t.episodeNames[s+'x'+n]=v.title||''
    }
    value=JSON.stringify(t)
   }
  }
 }catch{}
 home('result',ticket,value)
}
function passphrase(create){
 return new Promise((resolve,reject)=>{
  const popup=new BrowserWindow({parent:win,modal:true,width:570,height:410,autoHideMenuBar:true,
   webPreferences:{sandbox:true,contextIsolation:true,nodeIntegration:false,partition:'cove-pass',preload:local('pass-preload.js')}})
  protect(popup.webContents)
  function submit(e,value){
   if(e.sender!==popup.webContents||e.senderFrame!==popup.webContents.mainFrame||typeof value!=='string'||value.length>256||value.length<(create?12:1))return
   resolve(value);popup.destroy()
  }
  ipcMain.on('cove-pass',submit)
  popup.once('closed',()=>{
   ipcMain.removeListener('cove-pass',submit)
   reject(Error('Cancelled. Local lists are unchanged.'))
  })
  popup.loadFile(local('pass.html'),{hash:create?'create':'unlock'}).catch(()=>{if(!popup.isDestroyed())popup.destroy()})
 })
}
const drive=require('./drive')(safeStorage,async()=>{
 const result=await dialog.showMessageBox(win,{
  type:'question',title:'Google Drive',message:'Connect for this session only?',
  detail:'Secure storage is unavailable. Cove can sync until you quit. You will need to reconnect next time. To stay connected, unlock your desktop keyring and restart Cove.',
  buttons:['Connect for this session','Cancel'],defaultId:0,cancelId:1,noLink:true
 })
 return result.response===0
},slot=>db.tokens?.[slot],(slot,value)=>save({tokens:{...db.tokens,[slot]:value}}))
let busy=false
async function sync([op,host,body,slot,nonce,choice]){
 busy=true
 try{
  const mode=op==='claim'?(choice==='passphrase'||choice==='temporary'?choice:await drive.mode()):null
  const pass=mode==='passphrase'?await passphrase(true):null
  const headers={'Content-Type':'application/json'}
  if(op==='sync')headers.Authorization='Bearer '+drive.token(slot)
  const res=await fetch(cloud+'/'+op,{method:'POST',body,headers,redirect:'error',signal:AbortSignal.timeout(30000)})
  let r=await res.json()
  if(!res.ok||r.error)throw Error(r.error||'Sync failed')
  if(op==='claim'){
   const {owner}=JSON.parse(body)
   if(!/^[\w-]{43}$/.test(r.owner)||owner&&owner!==r.owner||!r.ticket?.includes('.'))throw Error('Check the selected account.')
   if(mode==='passphrase'){
    const record=await require('./vault').seal(slot,r.ticket,pass)
    if(!save({tokens:{...db.tokens,[slot]:record}}))throw Error('Could not save encrypted connection.')
    drive.remember(slot,r.ticket,'temporary')
   }else drive.remember(slot,r.ticket,mode)
   r={owner:r.owner,host}
  }
  home('cloud',op,r,nonce)
 }catch(e){home('cloud',op,{error:e.message},nonce)}
 finally{busy=false}
}

function handle(player,op,args){
 const [a,b,c,d]=args

 if(op==='ready')return {version,lite:!!db.lite,uses:homepage(),homepage:homepage(),store:false}
 if(op==='about')return fs.readFileSync(local('NOTICE.txt'),'utf8')+'\nSteamOS preview. Steam games are indexed locally. Drive sync is optional. Player uses Chromium and Ghostery network filters. EasyList, EasyPrivacy and URLhaus domain rules are downloaded when enabled. Optional uBlock lists use compatible network rules only.'
 if(op==='check'||op==='update')return void checkUpdates(player,!player&&!!a)
 if(op==='install')return void lineup.install(a)
 if(player){
  const w=page.webContents,u=w.getURL()
  if(op.startsWith('shield')){const result=shield.handle(op,a);if(op!=='shield')paint();return result}
  switch(op){
   case 'exit':return closePlayer()
   case 'panel':case 'keys':extra=Math.max(0,Math.ceil(a));layout();return
   case 'night':return nightState()
   case 'nightSet':save({night:a});night();return
   case 'lite':save({lite:!db.lite});return db.lite
   case 'tuck':if(overlay)full(true);return
   case 'leaveBar':case 'leave':
    if(overlay)full(true);else w.focus()
    if(op==='leaveBar'){cy=Math.max(cy,70);moveMouse(0,0)}
    return
   case 'home':return void w.loadURL(start).catch(()=>{})
   case 'reload':w.reload();return
   case 'back':if(w.navigationHistory.canGoBack())w.navigationHistory.goBack();else closePlayer();return
   case 'forward':w.navigationHistory.goForward();return
   case 'homepage':if(a&&!web(a))return false;return save({homepage:a})
   case 'go':{
    const v=a.trim(),url=web(v)?v:/^[\w.-]+\.\w+(\/.*)?$/.test(v)?'https://'+v:(db.lite?'https://lite.duckduckgo.com/lite/?q=':'https://duckduckgo.com/?q=')+encodeURIComponent(v)
    w.loadURL(url).catch(()=>{});w.focus();return
   }
   case 'site':return {host:web(u)?new URL(u).host:''}
   case 'full':full(!overlay);return
   case 'clear':return void w.session.clearCache()
   case 'pin':case 'source':
    if(web(u)){solo=false;closePlayer();home(op,u,op==='pin'?a.trim()||new URL(u).host:source)}
    return
   case 'episode':if(focus?.id){focus.season=a;focus.episode=b;home('episode',focus.id,a,b);paint()}return
  }
  return
 }
 const sites=db.sites||[]
 switch(op){
  case 'read':return db.prefs||'{}'
  case 'save':return save({prefs:a})
  case 'board':return db.board||'{}'
  case 'saveBoard':return save({board:a})
  case 'apps':return JSON.stringify(apps)
  case 'appsRevision':return appsRev
  case 'files':case 'detectedShows':return '[]'
  case 'sites':return JSON.stringify(sites)
  case 'site':return save({sites:b===-1?sites.filter(t=>t.id!==a):sites.map(t=>t.id===a?{...t,design:b}:t)})
  case 'savePin':if(web(a)){save({sites:[...sites,{url:a,name:b,design:c,site:true,id:'site:'+crypto.randomUUID()}]});home('resume')}return
  case 'launch':
   if(lineup.launch(a))return
   if(a==='tv.cove.player')play(homepage())
   else if(/^steam:\d+$/.test(a)&&apps.some(t=>t.id===a))shell.openExternal('steam://rungameid/'+a.slice(6))
   else play(sites.find(t=>t.id===a)?.url)
   return
  case 'profileState':return db.profiles||''
  case 'profileApply':if(!JSON.parse(a).active||!Array.isArray(JSON.parse(b)))return false;rev++;return save({profiles:a,titles:b})
  case 'profileReload':setImmediate(()=>win.reload());return
  case 'profileSignIn':shell.openExternal(cloud);return true
  case 'driveLocked':return drive.locked(a)
  case 'unlockDrive':
   if(busy||!drive.locked(a)||!/^(main|[a-f0-9]{32})$/.test(a))return false
   busy=true
   passphrase(false).then(pass=>require('./vault').open(a,db.tokens[a],pass)).then(ticket=>{
    drive.remember(a,ticket,'temporary')
    notice('toast','Drive unlocked · Sync now is available')
   }).catch(e=>notice('toast',e.message)).finally(()=>{busy=false})
   return true
  case 'profileForget':if(busy)return false;return drive.forget(a)
  case 'profileCloud':
   if(busy||!['claim','sync'].includes(a)||b!=='the-lineup'||!/^(main|[a-f0-9]{32})$/.test(d)||c.length>16000000)return false
   sync(args);return true
  case 'library':return db.titles||'[]'
  case 'saveLibrary':return save({titles:a})
  case 'sourceRevision':return rev
  case 'listURL':return web(a)
  case 'openTitle':play(a,'',JSON.parse(c||'null'));return
  case 'browseSource':play(sites.find(t=>t.id===c)?.url||homepage(),a);return
  case 'setSource':if(web(b)){rev++;home('sourceChange',a,b);return true}return false
  case 'listFetch':case 'listImage':case 'cachedCover':catalog(op,args);return
  case 'isFull':return win.isFullScreen()
  case 'full':win.setFullScreen(!win.isFullScreen());return
  case 'exit':setImmediate(()=>win.close());return
  case 'loaded':home('resume');return
 }
}
ipcMain.on('ask',(e,op,args)=>{
 const top=e.sender===win.webContents,player=e.sender===bar?.webContents
 let result=null
 try{if((top||player)&&e.senderFrame===e.sender.mainFrame)result=handle(player,op,args)}
 catch(err){console.error(op,err.message);result=false}
 e.returnValue=result??null
})
ipcMain.on('input',(e,op,k)=>{
 if(!page||e.sender!==bar.webContents)return
 if(op==='move'&&Array.isArray(k)&&k.length===3&&k.every(Number.isFinite))moveMouse(k[0],k[1],false,k[2])
 if(op==='click')moveMouse(0,0,true)
 if(op==='bar')showBar()
 if(op==='key'&&['Left','Right','Up','Down','Space','Escape','Enter'].includes(k)){
  if(k==='Escape'&&hidden)return showBar()
  for(const type of ['keyDown','keyUp'])page.webContents.sendInputEvent({type,keyCode:k})
 }
})
async function smoke(){
 const assert=require('node:assert/strict')
 const fixture=path.join(data,'Steam'),lib=path.join(fixture,'steamapps')
 fs.mkdirSync(lib,{recursive:true})
 fs.writeFileSync(path.join(lib,'appmanifest_120.acf'),'"name" "Demo Game"')
 fs.writeFileSync(path.join(lib,'appmanifest_121.acf'),'"name" "Proton 10"')
 const installed=scan(fixture)
 assert.equal(installed.length,2)
 assert.equal(installed[1].id,'steam:120')
 assert.equal(installed[1].wide,false)
 assert.equal(web('file:///etc/passwd'),false)
 const run=code=>win.webContents.executeJavaScript(code)
 assert.equal(await run('Cove.appsRevision()'),1)
 assert.equal(await run("settingsItems().some(i=>i.id==='@quit')"),true)
 assert.equal(await run("document.querySelectorAll('#grid .tile').length>0"),true)
 assert.equal(await run("apps.some(a=>a.id==='tv.cove.player')"),true)
 await run("press(22);press(21);CoveProfiles.open();press(4);Cove.save(JSON.stringify({test:true}))")
 assert.equal(JSON.parse(db.prefs).test,true)
 // Exercise the sandboxed password window with a disposable local ticket.
 const slot='a'.repeat(32)
 const typePass=async create=>{
  const popup=win.getChildWindows()[0]
  assert.ok(popup)
  if(popup.webContents.isLoading())await require('node:events').once(popup.webContents,'did-finish-load')
  const js=code=>popup.webContents.executeJavaScript(code)
  assert.equal(await js("typeof window.deck + typeof require"),'undefinedundefined')
  assert.equal(await js("document.querySelectorAll('input:not([hidden])').length"),create?2:1)
  await js("document.querySelectorAll('input').forEach(i=>i.value='test-only phrase 123');document.querySelector('button').click();true").catch(e=>{if(!popup.isDestroyed())throw e})
 }
 const pendingPass=passphrase(true)
 await typePass(true)
 const record=await require('./vault').seal(slot,'temporary.example',await pendingPass)
 save({tokens:{[slot]:record}})
 assert.ok(await run("Cove.driveLocked('"+slot+"')"))
 assert.ok(await run("Cove.unlockDrive('"+slot+"')"))
 await typePass(false)
 for(let i=0;busy&&i<100;i++)await new Promise(r=>setTimeout(r,50))
 assert.equal(drive.token(slot),'temporary.example')
 assert.ok(!fs.readFileSync(file,'utf8').includes('temporary.example'))
 assert.ok(drive.forget(slot))
 console.log('PASS: isolated passphrase prompt, encrypted persistence and unlock')
 const srv=require('node:http').createServer((req,res)=>res.end('<title>Test</title>Local player page'))
 await new Promise(r=>srv.listen(0,'127.0.0.1',r))
 play('http://127.0.0.1:'+srv.address().port)
 await new Promise(r=>setTimeout(r,1500))
 assert.equal(page.webContents.getTitle(),'Test')
 assert.equal(await page.webContents.executeJavaScript('typeof window.deck+typeof require'),'undefinedundefined')
 assert.equal(await bar.webContents.executeJavaScript("menu();let ok=!!open;shut();ok"),true)
 full(true)
 const br=code=>bar.webContents.executeJavaScript(code)
 for(let i=0;i<40&&!await br("!$('reveal').hidden");i++)await new Promise(r=>setTimeout(r,50))
 assert.equal(await br("!$('reveal').hidden"),true)
 assert.equal(page.getBounds().height,win.getContentSize()[1])
 await br("$('reveal').click()")
 await new Promise(r=>setTimeout(r,200))
 assert.equal(await br("padBar&&!$('reveal').offsetWidth"),true)
 await br("key(20)")
 assert.equal(hidden,true)
 full(false)
 full(true);cx=win.getContentSize()[0]/2;moveMouse(0,-1000)
 assert.equal(hidden,true)
 moveMouse(0,0,true);assert.equal(hidden,false)
 full(false)
 await br("cove('update')")
 for(let i=0;i<100&&!await br("sheet.textContent.includes('Boostline')");i++)await new Promise(r=>setTimeout(r,200))
 console.log("Player update response",await br("sheet.textContent"))
 assert.ok(await br("sheet.textContent.includes('Cove Player')&&sheet.textContent.includes('Driftline')"))
 await br("shut()")
 await br("blocker();shut();nightLight();shut();menu()")
 await new Promise(r=>setTimeout(r,300))
 if(process.env.SHOTS)fs.writeFileSync(path.join(process.env.SHOTS,'player.png'),(await bar.webContents.capturePage()).toPNG())
 await br("shut()")
 closePlayer();srv.close()
 await shield.update(true)
 for(const id of ['easylist','easyprivacy','urlhaus'])assert.ok(fs.statSync(path.join(data,'filters',id+'.txt')).size>200)
 console.log('PASS: live filter lists')

 assert.equal(await run("apps.filter(a=>a.get).length"),2)
 const before=await lineup.check()
 assert.equal(before[0].id,'apps');assert.ok(before[0].version)
 assert.ok(before[1].optional)
 await run("tab=3;render();pos=items.findIndex(a=>a.get);openItem()")
 await new Promise(r=>setTimeout(r,300))
 assert.equal(await run("document.querySelector('#winSheet').textContent.includes('Install both games')"),true)
 await run("press(4)")
 await lineup.install('games')
 await new Promise(r=>setTimeout(r,300))
 assert.equal((await lineup.check())[1].installed,before[1].version)
 assert.equal(await run("apps.filter(a=>a.storeGame&&!a.get&&a.id.startsWith('io.github')).length"),2)
 assert.equal(await run("tab=3;render();items.some(a=>a.name==='Boostline'&&!a.get)"),true)
 assert.equal(await run("tab=0;render();items.some(a=>a.name==='Driftline')"),true)
 assert.equal(await run("Array.from(grid.querySelectorAll('img')).filter(i=>/Boostline|Driftline/.test(i.src)&&i.naturalWidth>0).length"),2)
 for(const [w,h] of [[960,720],[1280,720],[1260,540],[1280,800]]){
  win.setContentSize(w,h)
  await new Promise(r=>setTimeout(r,200))
  for(const id of ['3x3','4x3','4x4','5x4','5x5']){
   const result=await run("(()=>{layout='"+id+"';nodes.clear();grid.textContent='';render();let img=grid.querySelector('img.wide'),b=grid.getBoundingClientRect();return [innerWidth,innerHeight,getComputedStyle(img).objectFit,b.bottom,document.querySelector('footer').getBoundingClientRect().top,getComputedStyle(grid).gridTemplateRows]})()")
   console.log('Adaptive grid',id,result)
   assert.equal(result[2],'contain');assert.ok(result[3]<=result[4]+1);assert.equal(result[5].split(' ').length,+id[2])
  }
 }
 for(const id of ['4x3','5x4']){
  await run("layout='"+id+"';nodes.clear();grid.textContent='';render()")
  await new Promise(r=>setTimeout(r,300))
  const geom=await run("(()=>{let t=grid.querySelector('.banner'),s=getComputedStyle(t,'::before');return [innerWidth,innerHeight,s.backgroundImage,s.filter,grid.getBoundingClientRect().bottom]})()")
  console.log('Grid',id,geom)
  assert.equal(await run("grid.querySelectorAll('.banner img.wide').length"),3)
  assert.notEqual(geom[2],'none');assert.match(geom[3],/blur/);assert.ok(geom[4]<geom[1])
  if(process.env.SHOTS)fs.writeFileSync(path.join(process.env.SHOTS,id+'.png'),(await win.webContents.capturePage()).toPNG())
 }
 for(const id of ['4x3','5x4']){
  const bounds=await run("(()=>{layout='"+id+"';nodes.clear();grid.textContent='';tab=6;render();return [grid.getBoundingClientRect().bottom,innerHeight]})()")
  console.log('Settings',id,bounds)
  assert.ok(bounds[0]<=bounds[1])
  if(process.env.SHOTS)fs.writeFileSync(path.join(process.env.SHOTS,'settings'+id+'.png'),(await win.webContents.capturePage()).toPNG())
 }
 console.log('PASS: real download, verification, installation, Home and Games, fullscreen arrow, controller return')
 assert.equal(await run('JSON.parse(Cove.read()).test'),true)
 console.log('PASS: launcher, navigation, save, isolated player, controls, return')
 app.exit(0)
}
if(!app.requestSingleInstanceLock())app.quit()
else app.whenReady().then(async()=>{
 session.defaultSession.protocol.handle('art',req=>{
  const p=images.get(new URL(req.url).pathname.slice(1))
  return p?require('electron').net.fetch(require('node:url').pathToFileURL(p).href):new Response('',{status:404})
 })
 session.fromPartition('persist:player').setPermissionRequestHandler((wc,permission,cb)=>cb(permission==='fullscreen'))
 apps=scan();rescan()
 shield=require('./shield')(data,()=>db.shield,v=>save({shield:v}),m=>cmd('error',m),session.fromPartition('persist:player'),()=>page?.webContents.getURL()||'')
 shield.build()
 win=new BrowserWindow({width:1280,height:800,backgroundColor:'#101e32',autoHideMenuBar:true,fullscreen:!test,webPreferences:trusted})
 protect(win.webContents)
 win.on('resize',layout)
 win.on('close',e=>{if(lineup.isBusy()&&!restarting){e.preventDefault();notice('toast','Please wait for installation to finish.')}})
 win.on('closed',()=>app.quit())
 win.on('focus',()=>{if(!page){rescan();home('resume')}})
 win.on('blur',()=>home('pause'))
 app.on('second-instance',(_,args)=>{win.show();win.focus();if(args.includes('--player')&&!page)play(homepage())})
 await win.loadFile(local('index.html'))
 const marker=process.env.COVE_START_CHECK
 delete process.env.COVE_START_CHECK
 if(marker&&path.basename(marker)==='ready'&&path.dirname(path.dirname(marker))===path.join(os.homedir(),'.local/opt')&&/^\.cove-update-[a-zA-Z0-9]+$/.test(path.basename(path.dirname(marker))))
  fs.writeFileSync(marker,version,{flag:'wx'})
 if(!test&&!solo)lineup.register().then(msg=>{if(msg&&msg!=='Steam library ready')notice('toast',msg)})
 if(test)await smoke()
 else if(solo)play(homepage())
}).catch(e=>{console.error(e);app.exit(1)})
if(test)app.on('web-contents-created',(_,wc)=>wc.on('console-message',(_,d)=>{if(d.level==='error'){console.error(d.message,d.lineNumber);app.exit(2)}}))

