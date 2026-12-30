// What Cove does differently on a PC: its dialogs, settings, updates and screensaver.
const Win=(()=>{
 const ask=Cove.ask,info=Cove.about,box=document.createElement('div'),bar=document.createElement('div');
 box.id='winSheet';bar.id='winBar';document.body.append(box,bar);
 let sheet=null,saver=null,editor=null,padAt=0,padSony=false;

 // Dialogs. A list of [label, action] or a line to type, with the same keys everywhere.
 function show(s){
  cancelOK();
  sheet=s;s.at=s.at||0;box.textContent='';
  const panel=el(box,'panel'+(s.long?' long':'')),title=document.createElement('strong');title.textContent=s.title;panel.append(title);
  if(s.text){const p=document.createElement('p');p.textContent=s.text;if(s.long){const w=el(panel,'rows text');w.append(p);s.scroll=w}else panel.append(p)}
  if(s.input){
   const i=s.field=document.createElement('input');if(s.input.secret)i.type='password';i.value=s.input.value||'';i.maxLength=s.input.cap;i.placeholder=s.input.hint||'';i.spellcheck=false;
   i.onkeydown=e=>{
    if(e.key==='Enter'){e.preventDefault();s.at=0;pick()}
    else if(e.key==='Escape'){e.preventDefault();back()}
    else if(e.key==='ArrowDown'){e.preventDefault();i.blur();s.at=0;mark()}
    e.stopPropagation()
   };
   panel.append(i)
  }
  const grid=!s.input&&!s.long&&s.items.length>1;
  s.cols=grid?2:1;if(grid)panel.classList.add('buttonSheet');
  s.rows=el(panel,'rows'+(grid?' menuGrid':''));
  s.items.forEach(([label,,src],n)=>{const r=el(s.rows,'choice',label);
   if(src){const img=document.createElement('img');img.src=src;img.alt='';img.className='artPreview';r.prepend(img)}
   r.onmouseenter=()=>{s.at=n;mark()};r.onclick=e=>{e.stopPropagation();s.at=n;pick()}});
  mark();if(s.field){s.field.focus();s.field.select();s.rows.querySelector('.active')?.classList.remove('active');if(Date.now()-padAt<1500)type()}
 }
 // A controller types with Cove's own keyboard.
 function type(){
  const s=sheet,i=s.field;
  Keys.open({label:s.title,value:i.value,kind:i.type,cap:i.maxLength,sony:padSony,enter:s.items[0][0],done:v=>{i.value=v;s.at=0;pick();if(sheet===s){i.focus()}},cancel:()=>{i.blur();s.at=0;mark()}})
 }
 function mark(){
  [...sheet.rows.children].forEach((r,n)=>r.classList.toggle('active',n===sheet.at));
  sheet.rows.children[sheet.at]?.scrollIntoView({block:'nearest'})
 }
 function shut(){if(Keys.on)Keys.cancel();const s=sheet;sheet=null;box.textContent='';document.activeElement?.blur?.();return s}
 function back(){const s=shut();s?.back?.()}
 function pick(){
  const s=sheet,item=s.items[s.at];if(!item)return;
  const value=s.field?.value.trim();
  if(s.field&&s.at===0&&!value&&s.input.need)return;
  shut();item[1]?.(value)
 }
 function key(k){
  if(k===4||k===97){back();return}
  if([23,66,96].includes(k)){pick();return}
  if(![19,20,21,22].includes(k))return;
  if(sheet.scroll&&(k===19||k===20)&&(k===20?sheet.scroll.scrollTop+sheet.scroll.clientHeight<sheet.scroll.scrollHeight-2:sheet.scroll.scrollTop>0)){sheet.scroll.scrollBy({top:(k===20?1:-1)*innerHeight*.3});return}
  if(sheet.field&&k===19&&sheet.at===0){if(Date.now()-padAt<200){type();return}sheet.field.focus();sheet.rows.querySelector('.active')?.classList.remove('active');return}
  const n=sheet.items.length;if(document.activeElement===sheet.field){sheet.field.blur();sheet.at=0}else sheet.at=choiceStep(sheet.at,k,n,sheet.cols);
  mark()
 }
 const menu=(title,items,o={})=>show({title,items,...o});
 function input(title,value,cap,button,done,hint=''){show({title,input:{value,cap,hint},items:[[button,v=>done(v)],['Cancel']]})}
 function choose(title,values,now,done,back){show({title,at:Math.max(0,now),items:values.map((v,n)=>[(n===now?'✓  ':'')+v,()=>done(n)]),back})}

 // The page's own keys go to whatever covers it.
 const pressPage=press,shortcutPage=shortcutInput,releasePage=releaseOK;
 press=k=>{
  used();
  if(Keys.on)return Keys.key({66:23,96:23,97:4,99:'back',82:'done'}[k]||k);
  if(sheet)return key(k);
  if(saver)return saverKey(k);
  if(editor)return editor.contentWindow.pinKey?.([66,96].includes(k)?23:k===97?4:k,inputKind);
  pressPage(k)
 };
 shortcutInput=k=>{used();if(Keys.on)Keys.key(k===2?'space':k<0?'left':'right');else if(saver)saverKey(k<0?21:22);else if(!sheet&&!editor)shortcutPage(k)};
 releaseOK=()=>{if(!Keys.on&&!sheet&&!saver&&!editor)releasePage()};
 box.addEventListener('contextmenu',e=>{if(e.target.matches('input'))return;e.preventDefault();e.stopPropagation();back()});
 box.addEventListener('click',e=>{if(e.target===box)back()});
 box.addEventListener('wheel',e=>e.stopPropagation(),{passive:true});
 addEventListener('keydown',e=>{if(e.key==='F11'){e.preventDefault();ask('full');setTimeout(render,60)}},true);

 // The screensaver starts after a while without input, as on the TV.
 const IDLE=[0,30,60,120,180,300,600,900],SPEED=[10,30,60,120,300,600],UNITS=['Off','°F','°C','°F and °C'],CLOCKS=['Same as Windows','12 hour','24 hour','Hidden'],
  SOURCES=['Featured (occasional downloads)','Offline gallery','Landscapes','Space','Fine art','My photos','Classic Chromecast (online)'];
 const g={mode:0,idle:3,speed:2,clock:0,date:true,units:1,city:'',lat:0,lon:0,credit:true,fit:false,album:'',names:false,...JSON.parse(localStorage.getItem('gallery')||'{}')};
 const keep=()=>localStorage.setItem('gallery',JSON.stringify(g));
 let last=Date.now(),told=0,pointer=0;
 let ticket=0;
 function editArt(a,back){
  const key=ask('gridKey');
  const lookup=()=>{
   const request=++ticket;
   if(!ask('gridArt',a.id,'preview',request)){toast('Add your SteamGridDB key first.');return}
   menu(a.name,[['Cancel',back]],{back,request,tile:a,text:'Loading SteamGridDB previews…'})
  };
  menu(a.name,[
   key?['Preview SteamGridDB artwork',lookup]:['Set up SteamGridDB',tileArt],
   ['Restore original artwork',()=>{if(ask('gridArt',a.id,'reset'))toast('Restoring original artwork…');back?.()}],
   ['Back',back]
  ],{back,text:'Search by Steam ID or exact app name. Restoring the original also stops automatic artwork changes for this tile.'})
 }
 function preview(request,images,error){
  if(sheet?.request!==request)return;
  const {tile:a,back}=sheet;
  const again=()=>editArt(a,back);
  const choices=images.map((src,i)=>['Use picture '+(i+1),()=>{
   if(ask('gridArt',a.id,'select',request,i)){toast('Artwork saved.');back?.()}
   else toast('Could not save artwork. Reopen the picker.')
  },src]);
  menu(a.name,[...choices,['Back',again]],{back:again,text:error||'Select a preview to apply it to this tile.'})
 }
 function tileArt(){
  const on=ask('steamArt'),key=ask('gridKey'),auto=ask('gridAuto');
  const select=()=>menu('Choose a tile',[...apps.filter(a=>!a.site&&!a.get).sort(byName).map(a=>[a.name,()=>editArt(a,select)]),['Back',tileArt]],{back:tileArt});
  menu('Tile artwork',[
   ['Steam downloads · '+(on?'On':'Off'),()=>{ask('steamArt',!on);tileArt()}],
   [key?'Replace SteamGridDB key':'Add SteamGridDB key',()=>show({title:'SteamGridDB personal key',input:{secret:true,cap:128,need:true},items:[['Save',v=>{if(!ask('gridKey',v))toast('Could not save the key.');tileArt()}],['Cancel',tileArt]]})],
   ...(key?[['Other stores · '+(auto?'On':'Off'),()=>{ask('gridAuto',!auto);tileArt()}]]:[]),
   ...(key?[['Remove SteamGridDB key',()=>{if(!ask('gridKey',''))toast('Could not remove the key.');tileArt()}]]:[]),
   ['Choose or reset a picture',select],['Done']
  ],{text:'Steam can look up missing game art by ID. Other stores sends game names to SteamGridDB for missing or non-wide artwork. Turn it on to use exact matches automatically. Its key is saved in Windows Credential Locker.'})
 }
 function used(){last=Date.now();if(last-told>500){told=last;ask('touched')}}
 for(const type of ['keydown','pointerdown','wheel','pointermove'])addEventListener(type,e=>{
  if(type==='pointermove'){if(!e.movementX&&!e.movementY)return;pointer=Date.now();document.body.classList.remove('winIdle')}
  used()
 },{capture:true,passive:true});
 setInterval(()=>{
  if(document.hidden||!document.hasFocus()&&!saver)return;
  if(Date.now()-pointer>4000)document.body.classList.add('winIdle');
  if(!saver&&!sheet&&!editor&&IDLE[g.idle]&&Date.now()-last>IDLE[g.idle]*1000)startSaver()
 },1000);
 const windowsClock=()=>/^h2/.test(new Intl.DateTimeFormat(undefined,{hour:'numeric'}).resolvedOptions().hourCycle);
 function startSaver(){
  if(saver)return;
  returnHome();boardState(false);
  ask('saver',true,g.mode===5?g.album:null,g.names);
  saver=document.createElement('iframe');saver.id='winFrame';saver.src='saver.html';
  const cover=document.createElement('div');cover.id='winCover';
  saver.onload=()=>saver?.contentWindow.init({mode:g.mode,clock:g.clock,use24:g.clock===2||!g.clock&&windowsClock(),date:g.date,credit:g.credit,fit:g.fit,seconds:SPEED[g.speed],units:g.units,city:g.city,lat:g.lat,lon:g.lon});
  cover.onclick=e=>{e.stopPropagation();endSaver()};
  cover.oncontextmenu=e=>{e.preventDefault();e.stopPropagation();saver.contentWindow.control(85)};
  cover.addEventListener('wheel',e=>{e.preventDefault();e.stopPropagation();const now=Date.now();if(now-(cover.last||0)>350){cover.last=now;saver.contentWindow.control(e.deltaY>0?22:21)}},{passive:false});
  document.body.append(saver,cover)
 }
 function endSaver(){
  if(!saver)return;
  saver.remove();saver=null;document.getElementById('winCover')?.remove();ask('saver',false);last=Date.now();boardState(true);focus()
 }
 function saverKey(k){if(k===21||k===22)saver.contentWindow.control(k);else if(k===99)saver.contentWindow.control(85);else endSaver()}
 const minutes=t=>t===0?'Off':t<60?t+' seconds':t/60+' min';
 function gallery(at=0){
  const on=v=>v?'On':'Off',again=n=>()=>{keep();gallery(n)};
  const flip=(k,n)=>()=>{g[k]=!g[k];again(n)()},list=(title,values,k,n)=>()=>choose(title,values,g[k],v=>{g[k]=v;again(n)()},again(n));
  menu('Cove Gallery',[
   ['Start now',startSaver],
   ['Photos  ·  '+SOURCES[g.mode],()=>choose('Photo source',SOURCES,g.mode,v=>{if(v===5){ask('albums');return}g.mode=v;again(1)()},again(1))],
   ['Idle time in Cove  ·  '+minutes(IDLE[g.idle]),list('Idle time in Cove',IDLE.map(minutes),'idle',2)],
   ['Change picture every  ·  '+minutes(SPEED[g.speed]),list('Slideshow speed',SPEED.map(minutes),'speed',3)],
   ['Clock  ·  '+CLOCKS[g.clock],list('Clock',CLOCKS,'clock',4)],
   ['Show date  ·  '+on(g.date),flip('date',5)],
   ['Weather  ·  '+UNITS[g.units],()=>choose('Temperature',UNITS,g.units,v=>{if(v&&!g.city)return city(v);g.units=v;again(6)()},again(6))],
   ['Weather city  ·  '+(g.city||'Choose city'),()=>city(g.units||1)],
   ['Photo credits  ·  '+on(g.credit),flip('credit',8)],
   ['Fit entire image  ·  '+on(g.fit),flip('fit',9)],
   ['My photos  ·  '+(g.album||'All folders'),()=>ask('albums')],
   ['Show my filenames  ·  '+on(g.names),flip('names',11)],
   ['Controls and sources',()=>menu('Cove Gallery',[['Back',again(12)]],{back:again(12),text:'Only landscape photos appear. Left, Right and the wheel change the photo. X, □ and a right-click pause. Any other key or a click returns to Cove.\n\nOnline modes show classic Chromecast images from Google-hosted links archived by Deirdre Connolly. Offline gallery includes Unsplash, NASA and The Met. Weather data by Open-Meteo (open-meteo.com), rounded and converted under CC BY 4.0. My photos stay on this PC.'})],
   ['Done']],{at})
 }
 function albums(names){
  choose('My photos',['All folders in Pictures',...names],g.mode===5?Math.max(0,names.indexOf(g.album)+1):0,n=>{g.mode=5;g.album=n?names[n-1]:'';keep();gallery(10)},()=>gallery(10))
 }
 function city(units){
  show({title:'Weather location',text:'Open-Meteo receives the search and the coordinates of the city you choose.',input:{value:'',cap:80,hint:'City or postal code',need:true},back:()=>gallery(7),items:[['Search',async q=>{
   toast('Searching…');
   try{
    const hits=(await (await fetch('https://geocoding-api.open-meteo.com/v1/search?count=8&name='+encodeURIComponent(q))).json()).results;
    choose('Choose a city',hits.map(h=>[h.name,h.admin1,h.country_code].filter(Boolean).join(', ')),-1,n=>{const h=hits[n];Object.assign(g,{city:h.name,lat:+h.latitude.toFixed(2),lon:+h.longitude.toFixed(2),units});keep();gallery(7)},()=>gallery(7))
   }catch(_){toast('No location found. Check the city or connection.')}
  }],['Cancel',()=>gallery(7)]]})
 }

 // Things Cove Player hands over.
 function pin(url,label,design){
  shut();endSaver();editor?.remove();
  const close=()=>{editor?.remove();editor=null;focus()};
  window.PinHost={label:()=>label,design:()=>String(design),finishTile(n){close();if(n>=0){ask('savePin',url,label,n);toast(label+' is on Home')}else ask('toPlayer')}};
  editor=document.createElement('iframe');editor.id='winFrame';editor.src='pin.html';
  editor.onload=()=>{editor?.contentWindow.inputDevice(inputKind);editor?.contentWindow.focus()};
  document.body.append(editor)
 }
 function source(url,id){
  endSaver();
  const all=JSON.parse(Cove.library()),none=()=>menu('My List',[['Close']],{text:'Add a title in My List first.'});
  const confirm=(t,back)=>menu((t.url?'Replace source':'Set source')+' for '+t.name+'?',[['Cancel',back],[t.url?'Replace source':'Set source',()=>{if(ask('setSource',t.id,url))toast('Source saved');else none()}]],{back,text:url+'\n\nOnly save a link you trust. Avoid private sign-in links.'});
  const list=()=>menu('My List  ·  Choose a title',[...all.map(t=>[t.name+'   ·   '+(t.type==='series'?'TV':'Movie')+'   '+(t.year||''),()=>confirm(t,list)]),['Cancel',()=>ask('toPlayer')]],{back:()=>ask('toPlayer')});
  if(!all.length)return none();
  const t=id&&all.find(x=>x.id===id);
  if(t)confirm(t,()=>ask('toPlayer'));else list()
 }

 // Apps and updates.
 const megabytes=n=>Math.max(1,Math.round(n/1048576))+' MB';
 const names={'tv.cove.launcher':'Cove','tv.cove.player':'Cove Player','io.github.mimmick.boostline':'Boostline','io.github.mimmick.driftline':'Driftline'};
 let wanted=null;
 function get(id){
  const label=names[id];
  if(info.store){menu('Get '+label+'?',[['Open the Microsoft Store',()=>ask('storePage',id)],['Not now']],{text:label+' is not installed on this PC.'});return}
  wanted=id;toast('Looking for '+label+'…');ask('check',true)
 }
 function offer(u){
  menu(u.label+' '+u.version,[[u.installed?'Update':'Install',()=>ask('install',u.id)],['Not now']],{text:(u.beta?'This is an experimental version. ':'')+(u.id.startsWith('io.github.')?'Close the game first. Cove will install it after checking the download. ':'')+'The download is '+megabytes(u.size)+' and is checked before it opens. '+(u.id==='tv.cove.launcher'?'Cove closes and opens again.':'Windows may ask if you trust it, because it is not signed yet.')})
 }
 function updates(quiet,list,error){
  if(wanted){
   const id=wanted,u=list.find(x=>x.id===id);wanted=null;
   if(u)offer(u);else menu(names[id],[['Close']],{text:error||names[id]+' has no Windows release yet. Check again later.'});
   return
  }
  const fresh=list.filter(u=>u.newer);
  if(quiet){
   if(fresh.length&&!ask('option','mute')&&!sheet&&!saver&&!editor)toast((fresh.length>1?fresh.length+' updates are':fresh[0].label+' '+fresh[0].version+' is')+' ready. Open Settings to install.');
   return
  }
  if(error){menu('Updates',[['Close']],{text:error});return}
  const games=Object.keys(names).filter(id=>id.startsWith('io.github.'));
  const status=games.map(id=>{
   const u=list.find(row=>row.id===id);
   if(!u)return names[id]+' · No matching Windows release';
   return u.label+' · '+(u.installed?'Installed '+u.installed:'Not installed')+' · Available '+u.version
  });
  const rows=fresh.map(u=>[u.label+'  ·  '+u.installed+' → '+u.version,()=>offer(u)]);
  for(const u of list)if(games.includes(u.id)&&!u.installed)rows.push(['Install '+u.label+' '+u.version,()=>offer(u)]);
  menu('Updates',[...rows,['Close']],{text:[fresh.length?'Select an update to install.':'No newer versions found for installed apps.',...status].join('\n')})
 }
 const progress=(label,n)=>{bar.textContent=n===101?'Installing '+label+'…':n<100&&label?'Downloading '+label+'  ·  '+n+'%':''};
 const getPlayer=()=>get('tv.cove.player');
 function service(name){
  menu(name+' is not installed',[['Look in the Microsoft Store',()=>ask('searchStore',name)],['Not now']],{text:'Install it from the Microsoft Store, then choose it here again.'})
 }
 function streaming(){
  menu('Streaming apps',[...['Netflix','Disney+','Prime Video','Hulu','Paramount+','Crunchyroll','Apple TV','Plex','Spotify'].map(n=>[n,()=>ask('searchStore',n)]),['Done']],{text:'Opens a search in the Microsoft Store. What is offered depends on your country.'})
 }
 function leave(){
  menu('Close Cove?',[['Keep Cove open'],['Close Cove',()=>ask('exit')],[Cove.ask('isFull')?'Leave full screen':'Full screen',()=>ask('full')]])
 }
 let starts=null,choosing=false;
 function startup(on,done){
  starts=on;if(tab===6)render();
  if(choosing){choosing=false;if(!done)menu('Open when Windows starts',[['Open Startup settings',()=>ask('settings','startupapps')],['Close']],{text:'Windows did not allow this change. You can change it in Windows’ own Startup settings.'});else toast(on?'Cove opens when Windows starts':'Cove no longer opens when Windows starts')}
 }
 const beta=player=>ask('option',player?'playerBeta':'beta')??true;
 function channel(player){
  const label=player?'Cove Player':'Cove';
  menu(label+' releases',[[(beta(player)?'':'✓  ')+'Stable  ·  Finished versions',()=>set(false)],[(beta(player)?'✓  ':'')+'Beta  ·  Newest features first',()=>set(true)]],{at:+beta(player),text:'Every Windows version is experimental for now, so Stable has nothing to offer yet.'});
  const set=v=>{ask('setOption',player?'playerBeta':'beta',v);render()}
 }
 settingsItems=()=>{
  const own=info.store?[['@check','Check for updates','↓'],['@store','Streaming apps','⊞'],['@about','Privacy and notices','ⓘ']]:
   [['@check','Check for updates','↓'],['@channel','Cove releases: '+(beta(false)?'Beta':'Stable'),'⚑'],['@browserChannel','Player releases: '+(beta(true)?'Beta':'Stable'),'⚑'],
    ['@auto','Auto checks: '+(ask('option','auto')??true?'On':'Off'),'↻'],['@mute','Update messages: '+(ask('option','mute')?'Off':'On'),'◉'],['@store','Streaming apps','⊞'],['@about','Privacy and notices','ⓘ']];
  const groups=[
   ['Profiles',[['@profiles','Profiles · '+CoveProfiles.name(),'◉']]],
   ['Appearance',[['@look','Appearance','◐'],['@grid','Grid · '+layoutName(layout),'▦'],['@tileStyle','Visual styles','◈'],['@dash','Dashboard','▥']]],
   ['Home',[['@banners','Banners','▤'],['@sports','Sports banner','★'],['@cinema','Movies & TV','✦'],['@watch','Continue watching','▷']]],
   ['Media',[['@art','Tile artwork','▧'],['@files','Scan local media','♫'],['@gallery','Gallery settings','▧'],['@ambient','Start screensaver','☾']]],
   ['This PC',[['@full','Full screen: '+(ask('isFull')?'On':'Off'),'⛶'],['@startup','Open with Windows: '+(starts?'On':'Off'),'⏻'],['@settings','Windows settings','⚙'],['@quit','Close Cove','✕']]],
   [info.store?'Microsoft Store':'Updates',own],
   ['History',[['@clear','Clear recents','↺']]]];
  if(starts===null){starts=false;ask('startup')}
  return groups.flatMap(([section,rows])=>rows.map(([id,name,glyph])=>({id,name,glyph,section})))
 };
 const openPage=openItem;
 const flip=k=>{ask('setOption',k,!(ask('option',k)??(k==='auto')));render()};
 const own={'@art':tileArt,'@full':()=>{ask('full');setTimeout(render,60)},'@startup':()=>{choosing=true;ask('startup',!starts)},'@settings':()=>Cove.launch('@settings'),'@quit':leave,
  '@check':()=>{toast('Checking for updates…');ask('check',false)},'@channel':()=>channel(false),'@browserChannel':()=>channel(true),'@auto':()=>flip('auto'),'@mute':()=>flip('mute'),
  '@store':streaming,'@about':()=>menu('Privacy and notices',[['Close']],{text:ask('about'),long:true})};
 openItem=()=>{const f=own[items[pos]?.id];if(f)f();else openPage()};
 return {editArt,preview,input,gallery,saver:startSaver,leave,service,pin,source,get,getPlayer,updates,progress,startup,albums,used,pad:sony=>{padAt=Date.now();padSony=sony;used()}}
})();
// The shared page inserts Continue watching independently. Preserve every
// existing saved position, including positions the user chose before upgrading.
{
 const refreshPage=refresh, player='tv.cove.player', flag='windows.playerPlaced.v1';
 let placed=localStorage.getItem(flag)==='1'||(prefs.order||[]).includes(player);
 refresh=function(){
  refreshPage();
  if(placed||!order.includes(player))return;
  const map=appIndex();
  order=order.filter(id=>id!==player);
  let at=0;
  while(at<order.length&&map.get(order[at])?.site)at++;
  order.splice(at,0,player);
  placed=true;
  save();
  localStorage.setItem(flag,'1');
  render();
 };
}
// Keep the full saved order. Filtering only changes which tiles are rendered.
const libraryTiles=(()=>{
 const read=key=>new Set(JSON.parse(localStorage.getItem('windows.'+key)||'[]'));
 const hidden=read('hidden'),added=read('added'),removed=read('removed');
 const persist=()=>{
  for(const [key,set] of Object.entries({hidden,added,removed}))
   localStorage.setItem('windows.'+key,JSON.stringify([...set]));
 };
 const home=a=>!hidden.has(a.id)&&!removed.has(a.id)&&
  (a.site||a.id==='tv.cove.player'||a.storeGame||a.storeMedia||added.has(a.id));
 function visible(list,section){
  if(section===2)return list.slice().sort(byName);
  return list.filter(a=>section===0?home(a):!hidden.has(a.id));
 }
 function choices(a){
  const id=a.id;
  if(hidden.has(id))return [['Unhide app',()=>{hidden.delete(id);persist()}]];
  const rows=a.site?[]:[['Edit artwork',()=>Win.editArt(a)]];
  if(home(a)){
   rows.push(['Move on Home',()=>{
    tab=0;move=id;backup=order.slice();
    const map=appIndex();
    pos=order.filter(key=>map.has(key)&&home(map.get(key))).indexOf(id)
   }]);
   rows.push(['Remove from Home',()=>{added.delete(id);removed.add(id);persist()}]);
  }else rows.push(['Add to Home',()=>{removed.delete(id);added.add(id);persist()}]);
  rows.push(['Hide app',()=>{hidden.add(id);persist();toast('Hidden · Restore from All Apps')}]);
  return rows
 }
 function reorder(next){
  const from=order.indexOf(move),to=order.indexOf(items[next]?.id);
  if(from>=0&&to>=0)order.splice(to,0,order.splice(from,1)[0])
 }
 return {visible,choices,reorder,hidden}
})();
menus[2]='All Apps';
inputDevice('keyboard');
refresh();
Cove.ask('loaded');
