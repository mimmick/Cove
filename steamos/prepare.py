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
(out/'package.json').write_text(json.dumps(dict(name='cove-steamos',version='0.1.0',main='main.js')))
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
bar='\n'.join(l for l in bar.splitlines() if not l.strip().startswith(("['Ad blocker',","['Night light',","['Search results',","site.host&&['Lite feeds")))
(out/'bar.js').write_text(bar.replace('experimental','SteamOS preview'))
p=out/'bar.html'
p.write_text(p.read_text().replace('ask.js','controls.js').replace('id="shield"','id="shield" hidden'))
