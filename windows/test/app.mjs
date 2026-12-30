// Runs both apps on a real Windows desktop and uses them through their own pages.
// node test/app.mjs FOLDER_WITH_EXES SCREENSHOT_FOLDER
import {chromium} from 'playwright-core';
import {spawn,execFileSync} from 'node:child_process';
import http from 'node:http';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
const [bin,shots]=process.argv.slice(2).map(p=>path.resolve(p));
const data=fs.mkdtempSync(path.join(os.tmpdir(),'cove-test-'));
fs.mkdirSync(shots,{recursive:true});
const env={...process.env,COVE_TEST:'1',COVE_TEST_ART:'1',COVE_DATA:data};
const wait=ms=>new Promise(r=>setTimeout(r,ms));
let failed=0;
const check=(name,ok,more='')=>{console.log((ok?'ok    ':'FAILED')+' '+name+(more!==''?'  '+more:''));if(!ok)failed++};
async function until(f,ms=15000){const end=Date.now()+ms;for(;;){let v;try{v=await f()}catch(e){v=null}if(v)return v;if(Date.now()>end)return null;await wait(150)}}
function desktop(name){
 execFileSync('powershell',['-NoProfile','-Command',`Add-Type -A System.Windows.Forms,System.Drawing;$s=[Windows.Forms.Screen]::PrimaryScreen.Bounds;$b=New-Object Drawing.Bitmap $s.Width,$s.Height;[Drawing.Graphics]::FromImage($b).CopyFromScreen(0,0,0,0,$b.Size);$b.Save('${path.join(shots,name+'.png')}')`]);
}
// The desktop's own mouse. Says whether Windows shows a pointer there now.
const mouse=(x,y,rest=0)=>execFileSync('powershell',['-NoProfile','-Command',`Add-Type -TypeDefinition 'using System;using System.Runtime.InteropServices;public class M{[StructLayout(LayoutKind.Sequential)]public struct I{public int s,f;public IntPtr c;public int x,y;}[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();[DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);[DllImport("user32.dll")]public static extern void mouse_event(int f,int x,int y,int d,IntPtr e);[DllImport("user32.dll")]public static extern bool GetCursorInfo(ref I i);public static string At(){I i=new I();i.s=Marshal.SizeOf(i);GetCursorInfo(ref i);return i.f==2?"no mouse":i.c!=IntPtr.Zero?"shown":"hidden";}}';[void][M]::SetProcessDPIAware();${x<0?'':`[void][M]::SetCursorPos(${x-1},${y});[M]::mouse_event(1,1,0,0,[IntPtr]::Zero);[void][M]::SetCursorPos(${x},${y});`}Start-Sleep -Milliseconds ${rest};[M]::At()`]).toString().trim();
// A few pages with adverts, frames and a long video.
const page=(title,body)=>`<!doctype html><meta charset=utf-8><title>${title}</title><body style="font:20px sans-serif">${body}`;
const wav=(()=>{const n=8000*1500,b=Buffer.alloc(44+n,128);b.write('RIFF',0);b.writeUInt32LE(36+n,4);b.write('WAVEfmt ',8);b.writeUInt32LE(16,16);b.writeUInt16LE(1,20);b.writeUInt16LE(1,22);b.writeUInt32LE(8000,24);b.writeUInt32LE(8000,28);b.writeUInt16LE(1,32);b.writeUInt16LE(8,34);b.write('data',36);b.writeUInt32LE(n,40);return b})();
const server=http.createServer((q,r)=>{
 const u=new URL(q.url,'http://x');
 const html={
  '/':page('Test home',`<h1>Test home</h1><div class="adsbygoogle-wrapper" id="ad">advert</div><a href="/second" id="next">next</a> <a href="/third" target="_blank" id="popup">new window</a><iframe src="http://localhost:${server.address().port}/frame" width=400 height=120></iframe>`),
  '/field':page('Field','<input style="font-size:24px;margin:0;width:300px;height:60px">'),'/frame':page('Frame','<div class="adsbygoogle-wrapper" id="ad">advert</div><p>frame</p>'),'/second':page('Second','<h1>Second</h1>'),'/third':page('Third','<h1>Third</h1>'),
  '/watch':page('Test Show Season 2 Episode 3 - Site',`<h1>Test Show</h1><video id=v src="/long.wav" controls style="width:600px;height:300px;background:#246"></video><button id=play onclick="navigator.mediaSession.metadata=new MediaMetadata({title:'Test Show S2 E3'});v.play()">Play</button><button id=big onclick="v.requestFullscreen()">Full</button>`)}[u.pathname];
 if(html){r.setHeader('content-type','text/html');r.end(html);return}
 if(u.pathname==='/long.wav'){
  const m=/bytes=(\d+)-(\d*)/.exec(q.headers.range||''),from=m?+m[1]:0,to=m&&m[2]?+m[2]:wav.length-1;
  r.writeHead(m?206:200,{'content-type':'audio/wav','accept-ranges':'bytes','content-length':to-from+1,...(m?{'content-range':`bytes ${from}-${to}/${wav.length}`}:{})});r.end(wav.subarray(from,to+1));return
 }
 r.statusCode=404;r.end()
});
await new Promise(r=>server.listen(0,'0.0.0.0',r));
const site='http://127.0.0.1:'+server.address().port;
fs.mkdirSync(path.join(data,'Cove','Player'),{recursive:true});
fs.writeFileSync(path.join(data,'Cove','Player','settings.json'),JSON.stringify({homepage:site+'/',blank:false,'shield.asked':true,'shield.own':'||127.0.0.1^*/blocked$document\n127.0.0.1,localhost###ad','shield.checked':Date.now()}));

const attach=async port=>until(async()=>{const b=await chromium.connectOverCDP('http://127.0.0.1:'+port);return b.contexts()[0]?.pages().length?b:null},40000);
const find=(b,test)=>until(()=>b.contexts()[0].pages().find(p=>test(p.url())));
const errors=[];
const listen=p=>p.on('pageerror',e=>errors.push(e.message));

// Cove Player by itself.
const player=spawn(path.join(bin,'CovePlayer.exe'),[],{env});
let gone=false;player.on('exit',()=>{gone=true});
let b=await attach(9332);check('Cove Player opens',!!b);
let bar=await find(b,u=>u.endsWith('/bar.html')),web=await find(b,u=>u.startsWith(site));
check('it opens its homepage',!!web);if(!web)desktop('player-stuck');
listen(bar);await web.waitForLoadState();
check('the address is shown',await until(async()=>(await bar.inputValue('#address'))===site+'/'),await bar.inputValue('#address'));
check('the ad blocker is on',await until(async()=>(await bar.textContent('#shield')).includes('On')));
const status=url=>web.evaluate(u=>fetch(u).then(r=>r.status,e=>'error '+e.message),url);
check('advert requests are stopped',await status('https://ad.doubleclick.net/ddm/adj/test')===403);
check('other requests pass',await status(site+'/second')===200);
const hidden=f=>until(()=>f.evaluate(()=>getComputedStyle(document.getElementById('ad')).display==='none'),6000);
check('advert boxes are hidden',!!await hidden(web));
const inner=await until(()=>web.frames().find(f=>f.url().includes('/frame')));
check('also in frames',!!inner&&!!await hidden(inner));
check('pages cannot see Cove’s names',await web.evaluate(()=>!('cove-shield' in window)&&!('cove-line' in window)&&!('native' in window)));
await web.evaluate(()=>{
 const target=document.createElement('button');
 target.id='padTarget';target.style='position:fixed;inset:0;width:100%;height:100%;z-index:99999;background:transparent;border:0';
 for(const event of ['mousemove','click','wheel'])target.addEventListener(event,e=>{if(e.isTrusted)target.dataset[event]='ok'});
 document.body.append(target);
});
await bar.evaluate(()=>cove('testCursor'));
check('controller cursor sends real WebView motion, click and wheel events',!!await until(()=>web.evaluate(()=>{
 const d=document.querySelector('#padTarget').dataset;
 return d.mousemove&&d.click&&d.wheel
})));
desktop('player');
await web.evaluate(()=>{delete document.querySelector('#padTarget').dataset.mousemove});
await bar.evaluate(()=>cove('testPad','idleEdge'));await wait(500);
check('virtual cursor at its boundary does not emit mouse movement',await web.evaluate(()=>!document.querySelector('#padTarget').dataset.mousemove));
await web.evaluate(()=>document.querySelector('#padTarget').remove());
await bar.click('#menu');await wait(700);desktop('player-menu');
check('the menu opens',await bar.isVisible('#sheet h2'));
check('Player menu has a two-column layout',await bar.evaluate(()=>getComputedStyle(document.querySelector('#sheet .list')).gridTemplateColumns.split(' ').length===2));await bar.keyboard.press('Escape');
await web.click('#popup');check('new windows open in the same page',await until(()=>web.url().endsWith('/third')));
await bar.click('#back');check('Back works',await until(()=>web.url()===site+'/'));
await bar.fill('#address',site+'/second');await bar.press('#address','Enter');check('typing an address works',await until(()=>web.url().endsWith('/second')));
// A controller types with Cove's own keyboard, in the address bar and in web pages.
const pad=(...a)=>bar.evaluate(a=>cove('testPad',...a),a),typing=()=>until(()=>bar.evaluate(()=>Keys.on&&document.getElementById('keys').offsetWidth>0),6000),stopped=()=>until(()=>bar.evaluate(()=>!Keys.on),4000);
await pad('y');check('Y opens the keyboard for the address',!!await typing());await wait(400);desktop('keyboard-address');
await pad('a');await pad('arrow',22);await pad('a');await wait(200);
check('and its keys type there',await bar.evaluate(()=>document.querySelector('#keys .line span').textContent)==='qw');
await pad('b');check('B closes it',!!await stopped()&&web.url().endsWith('/second'));
await web.evaluate(u=>{document.body.innerHTML='<form onsubmit="event.preventDefault();document.title=`Found `+find.value"><input id=find type=search placeholder="Search shows" style="font-size:24px;margin:20px"></form><button id=other style="font-size:24px">Other</button><br><iframe id=far width=500 height=120 src="'+u+'"></iframe>'},site.replace('127.0.0.1','localhost')+'/field');
const inside=await until(()=>web.frames().find(f=>f.url().endsWith('/field')));await wait(500);
const press=async sel=>{const [x,y]=await web.evaluate(sel=>{const r=document.querySelector(sel).getBoundingClientRect();return[(r.x+60)*devicePixelRatio,(r.y+30)*devicePixelRatio]},sel);const top=await bar.evaluate(()=>document.getElementById('bar').offsetHeight*devicePixelRatio);await pad('at',Math.round(x),Math.round(y+top))};
await press('#other');await wait(1300);check('a press elsewhere brings no keyboard',await bar.evaluate(()=>!Keys.on));
await press('#find');check('a search box on a website opens the keyboard',!!await typing());await wait(400);
await pad('a');await pad('arrow',22);await pad('a');await pad('y');await pad('a');await pad('x');await wait(500);desktop('keyboard-website');
check('and its keys type into the website',await web.inputValue('#find')==='qw ',JSON.stringify(await web.inputValue('#find')));
check('and it shows what is there',await bar.evaluate(()=>document.querySelector('#keys .line span').textContent)==='qw ');
await pad('start');check('Start sends the search',!!await until(async()=>(await web.title())==='Found qw',4000)&&!!await stopped(),await web.title());
await press('#far');check('a search box inside a frame opens it too',!!await typing());
await pad('a');check('and gets its keys',!!await until(async()=>(await inside.inputValue('input'))==='q',4000),await inside.inputValue('input'));
await pad('b');await stopped();
await web.goto(site+'/blocked').catch(()=>{});
check('blocked pages show a warning',await until(async()=>(await web.title())==='Page blocked'));desktop('player-warning');
await web.goto('https://example.com/');check('general rules hide adverts too',await until(()=>web.evaluate(()=>{let d=document.querySelector('.adsbygoogle-wrapper');if(!d){d=document.createElement('div');d.className='adsbygoogle-wrapper';d.textContent='advert';document.body.append(d)}return getComputedStyle(d).display==='none'}),6000));
await web.goto(site+'/watch');await web.click('#play');await wait(800);
function visibleControl(name,arrow){
 const file=path.join(shots,name+'.png');
 const count=execFileSync('powershell',['-NoProfile','-Command',`Add-Type -AssemblyName System.Drawing;$b=[Drawing.Bitmap]::new('${file}');$count=0;$x0=${arrow?'[int]($b.Width/2)-22':'10'};for($x=$x0;$x -lt $x0+44;$x++){for($y=2;$y -lt 24;$y++){$c=$b.GetPixel($x,$y);if(${arrow?'$c.R -lt 60 -and $c.G -lt 60 -and $c.B -gt 35 -and $c.B -lt 80':'$c.R -ge 20 -and $c.R -lt 55 -and $c.G -ge 35 -and $c.G -lt 65 -and $c.B -ge 48 -and $c.B -lt 100'}){$count++}}};$video=$b.GetPixel([int]($b.Width/2),[int]($b.Height/2));$b.Dispose();if($video.B -gt ($video.R+40) -and $video.G -gt ($video.R+15)){$count}else{0}`]);
 return Number(count.toString().trim())>100
}
await web.click('#big');check('full screen hides the controls',await until(()=>web.evaluate(()=>innerHeight>=screen.height-1&&innerWidth>=screen.width-1)));await wait(350);desktop('player-full');
const state=()=>bar.evaluate(()=>cove('testState'));
let st=await state();const wideScreen=st.wide;
check('a fullscreen video starts with nothing over it',!st.shown&&!st.strip,JSON.stringify(st));
// The hidden toolbar must not continually re-layout and refocus a video, even when the mouse never moves.
check('hidden fullscreen toolbar has no hide timer',await bar.evaluate(()=>overlayMode&&!overlayShown&&!tuckTimer));
await bar.evaluate(()=>{restBar(30);cove('tuck')});await wait(350);
check('stale tuck does not rearm the hidden toolbar',await bar.evaluate(()=>overlayMode&&!overlayShown&&!tuckTimer)&&!(await state()).open);
mouse(Math.round(wideScreen/2),6,250);st=await state();desktop('player-full-top');
check('the arrow shows at the top edge',st.shown);
check('the Windows desktop shows the arrow over video',visibleControl('player-full-top',true));
check('the time and episode show over a fullscreen video',/^(Playing|Paused)  0:0\d S2 E3$/.test(st.strip),st.strip);
for(const x of [300,wideScreen-400]){mouse(x,6,250);const now=await state();check('the arrow follows the mouse along the top',now.shown&&Math.abs(now.arrow+27-x)<8,JSON.stringify(now));if(x===300)desktop('player-full-arrow')}
mouse(300,200,250);st=await state();check('the arrow leaves with the mouse, and the time stays',!st.shown&&!!st.strip,JSON.stringify(st));
mouse(st.at[2]-30,st.at[1]+27,250);st=await state();desktop('player-full-hover');check('the episode lights up under the mouse',st.hot,JSON.stringify(st));
mouse(st.at[0]+30,st.at[1]+27,250);st=await state();check('and only there',!st.hot&&!!st.strip,JSON.stringify(st));
// Windows draws no pointer on a computer without a mouse, so what the page asks for counts as well.
const asked=()=>web.evaluate(()=>getComputedStyle(v).cursor==='none'?'hidden':'shown');
const pointer=async(x,y,rest)=>[mouse(x,y,rest),await asked()];
const right=(got,want)=>got[1]===want&&(got[0]===want||got[0]==='no mouse');
const moving=await pointer(wideScreen/2,500,300),still=await pointer(-1,0,4200);st=await state();
check('the mouse pointer hides after a few seconds',right(moving,'shown')&&right(still,'hidden')&&st.resting,moving+', then '+still);
check('the time goes away by itself',st.strip==='');
const back=await pointer(wideScreen/2+60,560,300);check('and the pointer comes back when it moves',right(back,'shown'),back);
const padBarAction=arg=>bar.evaluate(k=>cove('testArrow',k),arg);
await padBarAction('hover');await wait(500);
check('hovering never opens the toolbar',(st=await state()).shown&&!st.open,JSON.stringify(st));
await padBarAction('select');
check('A on the arrow focuses menu navigation',!!await until(()=>bar.evaluate(()=>padBar&&document.activeElement.id==='menu')));
check('toolbar overlays the fullscreen video',!!await until(async()=>(await state()).open)&&await web.evaluate(()=>!!document.fullscreenElement&&innerHeight>=screen.height-1));
await wait(350);desktop('player-full-toolbar');
check('the Windows desktop shows the toolbar over video',visibleControl('player-full-toolbar',false));
await padBarAction('select');check('A opens the highlighted menu',!!await until(()=>bar.isVisible('#sheet h2')));
await padBarAction('back');check('B restores toolbar focus',!!await until(()=>bar.evaluate(()=>!open&&padBar&&document.activeElement.id==='menu')));
await padBarAction('left');check('left highlights fullscreen',!!await until(()=>bar.evaluate(()=>document.activeElement.id==='full')));
await padBarAction('back');check('B restores cursor mode',!!await until(()=>bar.evaluate(()=>!padBar)));
check('after closing the toolbar the hide timer is cancelled',!!await until(()=>bar.evaluate(()=>!overlayShown&&!tuckTimer)));
// A mouse-opened toolbar still auto-hides exactly once, without scheduling the next tuck.
mouse(Math.round(wideScreen/2),6,250);
await bar.evaluate(()=>cove('testArrow','mouseOpen'));
check('visible mouse toolbar schedules a hide timer',!!await until(()=>bar.evaluate(()=>overlayShown&&!!tuckTimer)));
await bar.evaluate(()=>restBar(60));
check('mouse toolbar closes and does not schedule another hide',!!await until(async()=>!(await state()).open&&await bar.evaluate(()=>!overlayShown&&!tuckTimer)));
await web.evaluate(()=>document.exitFullscreen());check('and brings them back',await until(()=>web.evaluate(()=>innerHeight<screen.height-20)));
await b.close();execFileSync('taskkill',['/IM','CovePlayer.exe']);
check('it closes when asked',await until(()=>gone,8000));

// Cove, with a show in My List and a film file in no folder of its own.
const show={id:'tt0903747',type:'series',name:'Test Show',year:'2008',url:site+'/watch',season:2,episode:3,seasons:{1:7,2:13,3:13},updated:1,activity:1};
fs.mkdirSync(path.join(data,'Cove','Home'),{recursive:true});
fs.writeFileSync(path.join(data,'Cove','Home','settings.json'),JSON.stringify({titles:JSON.stringify([show]),'update.auto':false}));
const cove=spawn(path.join(bin,'Cove.exe'),[],{env});let closed=false;cove.on('exit',()=>{closed=true});
b=await attach(9331);check('Cove opens',!!b);
const home=await find(b,u=>u.endsWith('/index.html'));listen(home);
const tiles=await until(()=>home.evaluate(()=>apps.length>5&&apps.map(a=>[a.id,a.name,!!a.icon])),40000);
check('it finds the installed apps',!!tiles,tiles?tiles.length+' apps, '+tiles.filter(t=>!t[2]).length+' without a picture':'');
console.log('      '+(tiles||[]).map(t=>t[1]).join(', '));
check('Cove Player has a tile',!!tiles?.some(t=>t[0]==='tv.cove.player'));
await wait(6000);desktop('cove');
// Shared header must leave space for the new profile icon and both ribbons.
check('Home clock never overlaps the brand or banners',await home.evaluate(()=>{
 const body=document.body,clock=document.querySelector('#clock'),brand=document.querySelector('.brand'),ribbons=document.querySelector('#ribbons');
 const was=body.classList.contains('withboard'),saved=[...clock.childNodes];body.classList.add('withboard');
 let good=true;
 for(const time of ['12:59 pm','23:59',''])for(const date of ['','Wed, Dec 29','Wednesday']){
  clock.textContent=time;if(date){const stamp=document.createElement('div');stamp.className='stamp';stamp.textContent=date;clock.append(stamp)}
  const a=brand.getBoundingClientRect(),b=clock.getBoundingClientRect(),c=ribbons.getBoundingClientRect();
  good&&=a.right+1<=b.left&&b.right<=innerWidth*.317-1&&(!c.width||b.right<c.left)
 }
 clock.replaceChildren(...saved);body.classList.toggle('withboard',was);return good
}));
const popupGrid=await home.evaluate(()=>{
 const before=menu,old=opt,oldBanner=banner;menu=['One','Two','Three','Four','Five'].map(x=>[x,()=>{}]);menu.profile=true;opt=0;dialog();
 const rows=[...document.querySelectorAll('#overlay .choice')],a=rows[0].getBoundingClientRect(),b=rows[1].getBoundingClientRect(),c=rows[2].getBoundingClientRect();
 banner=0; // Even a prior ribbon focus cannot steal a popup's navigation.
 action(22);const right=opt;action(20);const down=opt;action(20);const last=opt;action(21);const edge=opt;
 menu=before;opt=old;banner=oldBanner;dialog();
 return {layout:Math.abs(a.top-b.top)<1&&a.left<b.left&&c.top>a.top,right,down,last,edge}
});
check('popup choices use directional grid navigation',popupGrid.layout&&popupGrid.right===1&&popupGrid.down===3&&popupGrid.last===4&&popupGrid.edge===4,JSON.stringify(popupGrid));
const appearanceGrid=await home.evaluate(()=>{
 const original=look.color;
 openLook();const cards=[...document.querySelectorAll('#look .customMenuGrid .setting')];
 // Layout offsets exclude the focus card's animated scale transform.
 const layout=cards.length===5&&cards[0].offsetTop===cards[1].offsetTop&&cards[0].offsetLeft<cards[1].offsetLeft&&cards[2].offsetTop>cards[0].offsetTop;
 lookKey(22);const right=lookRow===1;lookKey(21);const left=lookRow===0;
 lookKey(23);lookKey(20);document.querySelector('#look .setting.focus .stepArrow').click();const changed=look.color!==original,draft=look.color;
 lookKey(4);const groups=!!document.querySelector('#look .customMenuGrid')&&look.color===draft;lookKey(4);const canceled=look.color===original;
 openEditor('tiles',+look.glass);const styles=!!document.querySelector('#look .customMenuGrid');editorKey(4);
 return {layout,right,left,changed,groups,canceled,styles};
});
check('appearance categories navigate in a grid and back preserves the draft',Object.values(appearanceGrid).every(Boolean),JSON.stringify(appearanceGrid));
check('existing My List migrates to the Home profile',await home.evaluate(()=>{
 const p=JSON.parse(Cove.profileState()),t=JSON.parse(Cove.library())[0];
 return p.active==='main'&&p.save.profiles.main.titles[t.id].progress[2].episode===3&&t.url.includes('/watch')&&!JSON.stringify(p.save).includes(t.url);
}));

check('Player starts ahead of regular apps and stays where moved',await home.evaluate(()=>{
 const player='tv.cove.player',before=order.slice();
 if(order.find(id=>!appIndex().get(id)?.site)!==player)return false;
 order=order.filter(id=>id!==player).concat(player);save();refresh();
 const kept=order.at(-1)===player;
 order=before;save();refresh();
 return kept;
}));
check('Home filters apps and All Apps can hide, restore and pin them',await home.evaluate(()=>{
 const a=apps.find(t=>!t.site&&!t.get&&!t.storeGame&&!t.storeMedia&&t.id!=='tv.cove.player');
 if(!a)return false;
 const shown=section=>{tab=section;side=false;render();return items.includes(a)};
 const choose=name=>{
  pos=items.indexOf(a);side=false;options();opt=menu.findIndex(r=>r[0]===name);
  if(opt<0)throw Error(name);
  action(23);
 };
 if(shown(0)||!shown(2))return false;
 choose('Add to Home');if(!shown(0))return false;
 choose('Hide app');refresh();if(shown(0)||!shown(2)||!libraryTiles.hidden.has(a.id))return false;
 choose('Unhide app');if(!shown(0))return false;
 choose('Remove from Home');return !shown(0)&&shown(2)
}));
// Two bundled banners exercise the real picker without sending CI app names or keys.
const original=await home.evaluate(()=>{
 tab=2;side=false;render();pos=items.findIndex(a=>a.id==='tv.cove.player');
 const icon=items[pos].icon;options();opt=menu.findIndex(m=>m[0]==='Edit artwork');action(23);
 return icon
});
await home.click('text=Preview SteamGridDB artwork');
check('tile menu displays both candidate images before saving',!!await until(()=>home.evaluate(()=>{
 const images=[...document.querySelectorAll('.artPreview')];
 return images.length===2&&images.every(i=>i.naturalWidth===480)
})));
const selectedArt=await home.evaluate(()=>document.querySelectorAll('.artPreview')[1].src);
check('browsing preserves the original artwork',await home.evaluate(()=>appIndex().get('tv.cove.player').icon)===original);
await home.click('text=Use picture 2');
check('the selected preview becomes the tile',!!await until(()=>home.evaluate(()=>appIndex().get('tv.cove.player').icon) .then(icon=>icon===selectedArt)));
await home.evaluate(()=>Win.editArt(appIndex().get('tv.cove.player')));
await home.click('text=Restore original artwork');
check('reset restores the original tile',!!await until(async()=>await home.evaluate(()=>appIndex().get('tv.cove.player').icon)===original));
if(process.env.GITHUB_ACTIONS==='true'&&process.env.COVE_VERIFY_GAMES==='1'){
 await home.evaluate(()=>{tab=6;side=false;render();pos=items.findIndex(t=>t.id==='@check');openItem()});
 check('Settings sees installed versions of both games from the Windows registry',!!await until(()=>home.evaluate(()=>{
  const t=document.getElementById('winSheet').textContent;
  return ['Boostline','Driftline'].every(name=>t.includes(name+' · Installed 0.3.2 · Available '))
 }),45000));
 await home.keyboard.press('Escape')
}
check('it covers the screen',await home.evaluate(()=>Math.abs(innerWidth-screen.width)<3));
await home.evaluate(()=>{tab=6;side=false;pos=0;render()});await wait(500);desktop('cove-settings');
await home.evaluate(()=>{tab=3;side=false;pos=0;render()});await wait(700);desktop('cove-games');
await home.evaluate(()=>{tab=7;side=false;pos=0;render()});await wait(3500);desktop('cove-list');
await home.evaluate(()=>{window.typed='';Win.pad(false);Win.input('Search','',100,'Search',v=>{typed=v})});await wait(400);
check('Cove’s searches open the keyboard for a controller',await home.evaluate(()=>Keys.on));
await home.evaluate(()=>{for(const k of [96,22,96])press(k)});await wait(400);desktop('cove-keyboard');
await home.evaluate(()=>press(82));check('and take what it typed',await home.evaluate(()=>typed==='qw'&&!Keys.on&&!document.getElementById('winSheet').textContent));
await home.evaluate(()=>{Win.input('Search','',100,'Search',()=>{})});await wait(1600);await home.keyboard.press('Escape');
await home.evaluate(()=>{Win.input('Search','',100,'Search',()=>{})});check('but not for a keyboard and mouse',await home.evaluate(()=>!Keys.on));await home.keyboard.press('Escape');
check('My List gets titles from the internet',await home.evaluate(()=>new Promise(r=>{const old=myList.result;const t=setTimeout(()=>r(false),15000);myList.result=(n,d)=>{if(n===-5){clearTimeout(t);myList.result=old;r(JSON.parse(d||'null')!==null)}else old(n,d)};Cove.listFetch(-5,'series','tt0903747','')})));
await home.evaluate(()=>Win.saver());await wait(5000);desktop('cove-gallery');await home.keyboard.press('Escape');
check('the gallery closes',await home.evaluate(()=>!document.getElementById('winFrame')));

// From My List to the player and back.
await home.evaluate(()=>{const t=JSON.parse(Cove.library())[0];Cove.openTitle(t.url,t.name,JSON.stringify({id:t.id,filter:'All',counts:t.seasons,estimate:true,season:2,episode:3}),JSON.stringify({names:'2\x1f'+Array.from({length:13},(_,i)=>'Test part '+'abcdefghijklm'[i]+' of it').join('\x1f')+'\x1e',shelf:'',original:'',placed:false}))});
let p2=await attach(9332);check('Cove opens a show in Cove Player',!!p2);
bar=await find(p2,u=>u.endsWith('/bar.html'));web=await find(p2,u=>u.startsWith(site+'/watch'));listen(bar);
check('the player shows the episode',await until(async()=>(await bar.textContent('#clock')).startsWith('S2 E3')),await bar.textContent('#clock'));
await web.click('#play');check('and the play time',await until(async()=>/0:0[1-9] \/ 25:00/.test(await bar.textContent('#clock'))),await bar.textContent('#clock'));
// Android's episode questions.
const asks=()=>until(()=>bar.evaluate(()=>asking&&document.querySelector('#card h2').textContent),9000);
const paused=()=>web.evaluate(()=>v.paused);
await web.click('#big');await wait(700);
await web.evaluate(()=>{v.currentTime=1450});await wait(900);await web.evaluate(()=>{v.currentTime=1});
let question=await asks();check('the next episode is noticed',question==='Did the next episode start?',question);
check('playback waits for the answer',!!await until(paused,4000));await wait(400);desktop('player-ask-next');
check('it says why it asks',(await bar.textContent('#card .why'))==='The video ended and started over');
await bar.check('#card input[type=checkbox]');
check('autoplay answers by itself',!!await until(()=>bar.evaluate(()=>!asking&&now.episode===4),20000),await bar.textContent('#clock'));
check('and playback goes on',!!await until(async()=>!await paused(),4000));
await web.evaluate(()=>document.exitFullscreen());await wait(500);
await web.evaluate(()=>{navigator.mediaSession.metadata=new MediaMetadata({title:'Test Show S2 E7'})});
question=await asks();check('another episode is recognized',question==='Are you watching S2 E7?',question);await wait(400);desktop('player-ask-match');
const focused=()=>bar.evaluate(()=>{const e=document.activeElement;return e.ariaLabel?e.ariaLabel+' '+e.value:e.textContent});
for(const p of [['arrow',20],['arrow',20],['a']])await pad(...p);
check('a controller reaches the season',!!await until(async()=>await focused()==='Season 2',4000),await focused());await wait(300);desktop('player-ask-pad');
check('the selected field is lit',await bar.evaluate(()=>getComputedStyle(document.activeElement).borderTopColor)==='rgb(210, 255, 248)');
mouse(-1,0,300);check('a resting mouse lights nothing else',await bar.evaluate(()=>byPad()&&[...document.querySelectorAll('#card button:hover')].every(b=>getComputedStyle(b).borderTopColor==='rgba(205, 234, 255, 0.345)')),await bar.evaluate(()=>document.body.className+' '+[...document.querySelectorAll('#card button:hover')].map(b=>getComputedStyle(b).borderTopColor)));
await pad('a');for(let i=0;i<3;i++)await pad('arrow',19);
check('up changes the episode',!!await until(async()=>await focused()==='Episode 7',4000),await focused());
await pad('a');await pad('a');check('a controller can answer',!!await until(async()=>(await bar.textContent('#clock')).startsWith('S2 E7'),5000),await bar.textContent('#clock'));
await wait(500);
// The episode over a fullscreen video, with a controller.
await web.click('#big');await wait(700);
for(const [k,want] of [[20,'S2 E6'],[19,'S2 E7']]){
 await bar.evaluate(()=>cove('testArrow','hover'));st=await until(async()=>{const s=await state();return s.strip&&s},4000);
 if(st)await pad('at',st.at[2]-30,st.at[1]+27);
 const opened=await until(()=>bar.evaluate(()=>!!steer),4000);await pad('arrow',k);await wait(300);
 check('only the episode shows the choice',await bar.evaluate(()=>document.activeElement===document.body));if(k===20)desktop('player-steer');await pad('a');
 check('a controller sets '+want+' over a fullscreen video',!!opened&&!!await until(async()=>(await bar.textContent('#clock')).startsWith(want),4000)&&!!await until(async()=>!(await state()).open,3000),await bar.textContent('#clock'))
}
await web.evaluate(()=>document.exitFullscreen());await wait(500);
await bar.evaluate(()=>{padAt=0});await bar.click('#clock');await wait(400);await bar.click('#sheet .row:nth-of-type(2) button:last-child');await wait(300);desktop('player-episode');
check('the episode can be changed',(await bar.textContent('#clock')).startsWith('S2 E8'));
check('confirmed progress reaches Cove immediately without leaving Player',!!await until(()=>home.evaluate(()=>JSON.parse(Cove.library())[0].episode===8),6000));
await bar.keyboard.press('Escape');
await bar.click('#menu');await bar.click('text=Add this page to Cove');await wait(300);await bar.click('text="Add"');
const pin=await until(()=>home.frames().find(f=>f.url().endsWith('/pin.html')));check('a page can become a tile',!!pin);
await wait(900);desktop('cove-pin');
await home.evaluate(()=>{inputDevice('pad');Win.pad(false);press(96)});
check('controller opens icon picker',!!await until(()=>pin.evaluate(()=>!!document.querySelector('.iconGrid'))));
const icon=await pin.evaluate(()=>document.querySelector('.iconGrid .selected')?.getAttribute('aria-label'));
await home.evaluate(()=>press(22));
check('controller moves to another icon',!!await until(()=>pin.evaluate(old=>document.querySelector('.iconGrid .selected')?.getAttribute('aria-label')!==old,icon)));
await home.evaluate(()=>press(96));
check('controller chooses the icon',!!await until(()=>pin.evaluate(()=>!document.querySelector('.iconGrid'))));
await home.evaluate(()=>{press(19);press(96)});
check('controller can save the tile',await until(()=>home.evaluate(()=>JSON.parse(Cove.sites()).length===1)));
// Watch, while the player is already open behind Cove or minimized.
const front=(minimize='')=>execFileSync('powershell',['-NoProfile','-Command',`Add-Type -TypeDefinition 'using System;using System.Runtime.InteropServices;public class F{[DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();[DllImport("user32.dll")]public static extern int GetWindowThreadProcessId(IntPtr h,out int p);[DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr h,int n);}';${minimize&&`[void][F]::ShowWindow((Get-Process ${minimize}).MainWindowHandle,6);Start-Sleep -Milliseconds 500;`}$p=0;[void][F]::GetWindowThreadProcessId([F]::GetForegroundWindow(),[ref]$p);(Get-Process -Id $p).ProcessName`]).toString().trim();
for(const minimize of ['','CovePlayer']){
 spawn(path.join(bin,'Cove.exe'),[],{env});
 const before=await until(()=>front()==='Cove'&&'Cove',10000);
 if(!minimize)check('Cove knows the episode while the player stays open',!!await until(()=>home.evaluate(()=>JSON.parse(Cove.library())[0].episode===8),6000));
 if(minimize)front(minimize);
 await home.evaluate(()=>{const t=JSON.parse(Cove.library())[0];Cove.openTitle(t.url,t.name,JSON.stringify({id:t.id,filter:'All',counts:t.seasons,estimate:true,season:t.season,episode:t.episode}),'{}')});
 const after=await until(()=>front()==='CovePlayer'&&'CovePlayer',8000);
 check('Watch brings an open player forward'+(minimize?' from the taskbar':''),before&&after,before+', then '+(after||front()));
}
// Choosing a page as the source of a title in My List.
await home.evaluate(()=>{const t=JSON.parse(Cove.library())[0];Cove.browseSource(t.id,'{}','')});
check('choosing a source shows Set Source in place of the tile button',!!await until(async()=>await bar.isVisible('#source')&&!await bar.isVisible('#tile'),6000));
await wait(1200);desktop('player-source');
await until(()=>bar.isEnabled('#source'));await bar.click('#source');
check('and it goes to Cove',!!await until(()=>home.evaluate(()=>/(Replace|Set) source for/.test(document.getElementById('winSheet').textContent)),6000));
await home.keyboard.press('Escape');
const running=()=>execFileSync('tasklist',['/FI','IMAGENAME eq CovePlayer.exe','/NH']).toString().includes('CovePlayer.exe');
spawn(path.join(bin,'CovePlayer.exe'),[],{env});await until(()=>front()==='CovePlayer',8000);front('Cove');const apart=await until(()=>front()==='CovePlayer',4000);
const ran=running();await bar.click('#power',{noWaitAfter:true}).catch(()=>{});
check('the power button ends Cove Player',ran&&!!await until(()=>!running(),6000));
check('and brings Cove forward',!!apart&&!!await until(()=>front()==='Cove',6000),front());
await p2.close().catch(()=>{});
check('Cove hears where you stopped',await until(()=>home.evaluate(()=>{const t=JSON.parse(Cove.library())[0];return t.season===2&&t.episode===8}),12000),await home.evaluate(()=>{const t=JSON.parse(Cove.library())[0];return 'S'+t.season+' E'+t.episode}));
await wait(700);desktop('cove-after');
// Switch only after ending playback. Exercise profile projection and a real
// WebView reload, then return to Home without losing the original progress.
const pickProfile=async label=>{
 await home.evaluate(label=>{
  tab=6;side=false;render();pos=items.findIndex(i=>i.id==='@profiles');openItem();
  opt=menu.findIndex(r=>r[0]===label);if(opt<0)throw Error(label);action(23)
 },label)
};
await pickProfile('Create profile');
// Use the real Windows input dialog.
await home.locator('#winSheet input').fill('QA guest');
await home.locator('#winSheet input').press('Enter');
await wait(200);
let profileOrigin=await home.evaluate(()=>performance.timeOrigin);
await home.evaluate(()=>{opt=menu.findIndex(r=>r[0]==='Switch profile');action(23)});
check('a new profile starts with an empty My List',!!await until(()=>home.evaluate(origin=>performance.timeOrigin!==origin&&CoveProfiles.name()==='QA guest'&&JSON.parse(Cove.library()).length===0,profileOrigin).catch(()=>false),10000));
await pickProfile('Switch to Home');await wait(200);
profileOrigin=await home.evaluate(()=>performance.timeOrigin);
await home.evaluate(()=>{opt=menu.findIndex(r=>r[0]==='Switch profile');action(23)});
check('switching back restores the prior episode',!!await until(()=>home.evaluate(origin=>performance.timeOrigin!==origin&&CoveProfiles.name()==='Home'&&JSON.parse(Cove.library())[0]?.episode===8,profileOrigin).catch(()=>false),10000));

// A hold changes the focused action without opening playback on release.
await home.evaluate(()=>{
 tab=7;side=false;render();myList.resume(JSON.parse(Cove.library())[0]);press(96)
});
await wait(950);
check('holding Watch arms Watch Together until deselected',await home.evaluate(()=>{
 releaseOK();
 const play=()=>document.querySelector('#library .action1');
 const armed=play()?.textContent==='Watch Together'&&play().classList.contains('togetherReady');
 myList.key(22);
 const reset=play()?.textContent==='Watch'&&!play().classList.contains('togetherReady');
 myList.key(21);
 return armed&&reset
}));
await home.locator('#library .action1').click({delay:950,timeout:5000});
check('pointer release waits for a separate click',await home.evaluate(()=>document.querySelector('#library .action1')?.textContent==='Watch Together'));
await home.locator('#library .action1').click({timeout:5000});
check('second click opens the partner picker',await home.evaluate(()=>document.querySelector('.libControls')?.textContent.includes('Watch with QA guest')));
const again=spawn(path.join(bin,'Cove.exe'),[],{env});let second=false;again.on('exit',()=>{second=true});
check('only one Cove runs at a time',await until(()=>second,8000));
await b.close();execFileSync('taskkill',['/IM','Cove.exe']);check('Cove closes when asked',await until(()=>closed,8000));
check('settings are saved',await until(()=>JSON.parse(fs.readFileSync(path.join(data,'Cove','Home','settings.json'))).sites?.includes('Test Show')));
check('no errors in Cove’s pages',!errors.length,errors.join(' | '));
server.close();server.closeAllConnections();
console.log(failed?failed+' checks failed':'All checks passed');process.exit(failed?1:0);
