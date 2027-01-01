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
for f in ['main.js','preload.js','controls.js']: shutil.copy(f,out)
(out/'package.json').write_text(json.dumps(dict(name='cove-steamos',version='0.1.1',main='main.js')))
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

for f in ['lineup.js','shield.js']: shutil.copy(f,out)
with (out/'windows.css').open('a') as css: css.write(Path('deck.css').read_text())
p=out/'index.html'
p.write_text(p.read_text().replace('if(item.edge)d.style.setProperty','if(item.edge||item.icon)d.style.setProperty').replace("'+item.edge+'","'+(item.edge||item.icon)+'"))
p=out/'windows.js'
t=p.read_text().replace('Opening GitHub releases…','Checking The Line-Up…').replace('Check for updates','The Line-Up · Games')
i=t.index(' function offer(u)')
j=t.index(' function updates(',i)
t=t[:i]+""" function offer(u){
  menu('The Line-Up',[['Install both games',()=>ask('install',u.id)],['Cancel']],{text:'Download Boostline and Driftline for SteamOS (3.5 MB)? Cove verifies the download and adds both games to your library. Close running games first.'})
 }
"""+t[j:]
t=t.replace("for(const u of list)if(games.includes(u.id)&&!u.installed)rows.push(['Install '+u.label+' '+u.version,()=>offer(u)]);","if(list.length)rows.push([list.every(u=>u.installed)?'Reinstall both games':'Install both games',()=>offer(list[0])]);").replace("menu('Updates',[...rows","menu('The Line-Up',[...rows").replace("No newer versions found for installed apps.","SteamOS game package").replace("Available '+u.version","Package '+u.version")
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
s=s.replace("['Check for updates','Version '","['Player version','Version '").replace("Sites can change how they show adverts, so some may still appear.","Network filtering only. Cosmetic filters and extension scripts are not supported.")
p.write_text(s)

for name in ['Boostline','Driftline']:
 shutil.copy(root/'game-art'/name.lower()/'android/res/drawable-xhdpi/banner.png',out/(name+'.png'))
p=out/'bar.html'
p.write_text(p.read_text().replace('id="updates" title="Check for updates">Updates','id="updates" hidden title="Player version">Version'))
