from pathlib import Path
import shutil,re,json
root=Path('..')
src=root/'android-test/app/src/main'
ui=root/'windows/ui'
out=Path('dist/resources/app')
out.mkdir(parents=True,exist_ok=True)
for f in src.joinpath('assets').iterdir():
 if f.is_file(): shutil.copy(f,out)
for f in ['keys.js','keys.css','cove.css','home/windows.css','player/bar.css','player/bar.html','home/NOTICE.txt']:
 shutil.copy(ui/f,out)
shutil.copy(src/'res/drawable-nodpi/web_banner.webp',out/'player.webp')
for f in ['main.js','drive.js','preload.js','controls.js']: shutil.copy(f,out)
(out/'package.json').write_text(json.dumps(dict(name='cove-steamos',version='0.1.4',main='main.js')))
# Apply the desktop transformations to the same TV layout as the Windows build.
index=(out/'index.html').read_text()
rules=(root/'windows/build.rs').read_text().split('p.text("home/index.html"')[1].split('p.text("home/pin.html"')[0]
for line in rules.splitlines():
 if line.strip().startswith('("'):
  a,b=json.loads('['+line.strip()[1:-2]+']')
  assert a in index,a
  index=index.replace(a,b)
(out/'index.html').write_text(index.replace('Cove TV','Cove').replace('</script><script src="windows.js"></script>','</script><script src="windows.js"></script><script src="controls.js"></script>'))
p=out/'pin.html'
p.write_text(p.read_text().replace('<script src="palette.js">','<script>const Pin=parent.PinHost</script><script src="palette.js">'))
bridge=(ui/'home/bridge.js').read_text().replace('chrome.webview.hostObjects.sync.cove','window.deck')
(out/'bridge.js').write_text(bridge.replace("'subscriptions',","").replace("'bannerScores','homeScores','scores',",""))
win=(ui/'home/windows.js').read_text()
win=win.replace("if(!saver&&!sheet&&!editor&&IDLE","if(false&&IDLE").replace("const rows=a.site?[]:[['Edit artwork',()=>Win.editArt(a)]];","const rows=[];")
win=win.replace("return groups.flatMap", """return groups.map(([s,r])=>[s==='This PC'?'SteamOS':s,r.filter(([id])=>!['@art','@files','@gallery','@ambient','@startup','@settings','@auto','@mute','@store','@channel','@browserChannel','@sports','@cinema','@banners'].includes(id))]).flatMap""").replace("toast('Checking for updates…')","toast('Opening GitHub releases…')")
(out/'windows.js').write_text(win)
bar=(ui/'player/bar.js').read_text().replace('chrome.webview.hostObjects.sync.cove','window.deck')
bar='\n'.join(l for l in bar.splitlines() if not l.strip().startswith(("site.host&&['Lite feeds")))
(out/'bar.js').write_text(bar.replace('experimental','SteamOS preview'))
p=out/'bar.html'
p.write_text(p.read_text().replace('ask.js','controls.js').replace('id="shield"','id="shield" hidden'))

for f in ['lineup.js','shield.js','releases.js','swap.sh']: shutil.copy(f,out)
with (out/'windows.css').open('a') as css: css.write(Path('deck.css').read_text())
p=out/'index.html'
p.write_text(p.read_text().replace('if(item.edge)d.style.setProperty','if(item.edge||item.icon)d.style.setProperty').replace("'+item.edge+'","'+(item.edge||item.icon)+'"))
p=out/'windows.js'
t=p.read_text().replace('Opening GitHub releases…','Checking for updates…')
i=t.index(' let wanted=null;')
j=t.index(' const progress=',i)
t=t[:i]+""" function get(id){toast('Checking The Line-Up…');ask('check',true)}
 function updates(gameOnly,packages,error){
  updatePanel(packages,error,gameOnly,(title,text,rows)=>menu(title,[...rows,['Close']],{text}),id=>ask('install',id))
 }
"""+t[j:]
t=Path('update-ui.js').read_text()+'\n'+t
p.write_text(t)
p=out/'bar.html'
p.write_text(p.read_text().replace('id="shield" hidden','id="shield"').replace('<header','<button id="reveal" hidden aria-label="Show controls">⌄</button><header'))
with (out/'bar.css').open('a') as css:
 css.write("""
#reveal{width:100%;height:100%;padding:0 0 7px;background:#1b2539;color:white;font:700 25px/1 sans-serif}
body.folded>:not(#reveal){display:none!important}
#reveal:hover{background:#394862}
@media(min-width:950px){
 #sheet .list{grid-template-columns:repeat(3,minmax(0,1fr));gap:12px}
 #sheet .list>button{min-height:84px;font-size:18px;border-radius:14px}
 #sheet .list small{font-size:14px}
}
#sheet .list>button:focus{background:#eff6ff;color:#142039}
#sheet .list>button:focus small{color:#283550}
""")
p=out/'bar.js'
s=p.read_text().replace("function shut(){","""function menuBack(){
 const title=sheet.querySelector('h2')?.textContent
 if(['Your own filters','Filter lists'].includes(title)){again(blocker);return true}
 if(['Night light','Ad blocker','Homepage','Add this page to Cove','Privacy and notices'].includes(title)){again(menu);return true}
 return shut()
}
function shut(){""").replace("if(k===4){shut();return}","if(k===4){menuBack();return}").replace('if(!shut()){if(padBar)','if(!menuBack()){if(padBar)').replace("$('back').onclick=()=>{shut();cove('back')}","$('back').onclick=()=>{if(open)menuBack();else cove('back')}").replace('sheet.hidden=false;steer', 'sheet.hidden=false;steer')
s=s.replace('sheet.hidden=false;open=',"$('back').disabled=false;sheet.hidden=false;open=").replace('sheet.hidden=true;sheet.replaceChildren()',"$('back').disabled=!now.back;sheet.hidden=true;sheet.replaceChildren()").replace("disabled=!s.back","disabled=!open&&!s.back")
s=s.replace("['Start page','A search field from Cove',()=>save('')],","").replace("save('default')","save('https://fmhy.net/')")
s=s.replace("Sites can change how they show adverts, so some may still appear.","Network filtering only. Cosmetic filters and extension scripts are not supported.")
p.write_text(s)

for name in ['Boostline','Driftline']:
 shutil.copy(root/'game-art'/name.lower()/'android/res/drawable-xhdpi/banner.png',out/(name+'.png'))
p=out/'bar.js'
p.write_text(Path('update-ui.js').read_text()+'\n'+p.read_text())

for f in ['steam_games.py','vault.js','pass-preload.js','pass.html','pass.js']: shutil.copy(f,out)
p=out/'bridge.js'
p.write_text(p.read_text().replace("'profileSignIn',","'profileSignIn','driveLocked','unlockDrive',"))
p=out/'profiles.js'
s=p.read_text().replace('function enterCode(){',"function enterCode(choice='default'){").replace("function send(op,data,key=state.active){","function send(op,data,key=state.active,choice='default'){").replace('JSON.stringify(data),key,nonce)','JSON.stringify(data),key,nonce,choice)').replace("send('claim',{code,owner:state.owner||''})","send('claim',{code,owner:state.owner||''},state.active,choice)")
s=s.replace("['Enter pairing code',later(enterCode)]","['Remember with Cove passphrase',later(()=>enterCode('passphrase'))],['Connect for this session',later(()=>enterCode('temporary'))],['Use desktop keyring',later(()=>enterCode('default'))]")
s=s.replace("if(state.connected){\n   rows.push([answer", """if(state.connected){
   if(api.driveLocked(state.active))rows.push(['Unlock Google Drive',later(()=>{if(!api.unlockDrive(state.active))toast('Wait for sync to finish')})]);
   rows.push([answer""")
assert 'Unlock Google Drive' in s and 'Remember with Cove passphrase' in s and 'driveLocked' in (out/'bridge.js').read_text()
p.write_text(s)

p=out/'index.html'
s=p.read_text().replace("if((layout==='4x3'||layout==='5x4')&&item.wide)","if(item.wide)")
p.write_text(s)
