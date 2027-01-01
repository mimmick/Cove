'use strict'
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path')
const {execFileSync,spawn}=require('node:child_process')
const {createHash}=require('node:crypto')
const releases=require('./releases')
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'Cove updater tests '))
const root=path.join(tmp,'User with spaces'),opt=path.join(root,'.local/opt')
const games=path.join(opt,'Cove-Games'),apps=path.join(opt,'Cove-SteamOS')
const write=(p,s)=>{fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,s,{mode:0o755})}
const sha=b=>createHash('sha256').update(b).digest('hex')
function asset(id,v,buf){
 const tag_name='steamos-'+id+'-v'+v,name='Cove-'+(id==='games'?'Games-':'')+'SteamOS-'+v+'-Setup.tar.gz'
 return {tag_name,prerelease:true,assets:[{state:'uploaded',name,browser_download_url:'https://github.com/mimmick/Cove/releases/download/'+tag_name+'/'+name,digest:'sha256:'+sha(buf),size:buf.length}]}
}
function pack(name){return execFileSync('tar',['czf','-',name],{cwd:tmp})}
async function run(){
 const ok='#!/bin/bash\necho started > "$COVE_START_CHECK"\necho new > "$HOME/result"\n'
 const old='#!/bin/bash\necho old > "$HOME/result"\n'
 write(path.join(tmp,'Cove-Apps-Setup/data/resources/app/package.json'),JSON.stringify({name:'cove-steamos',version:'0.1.10'}))
 write(path.join(tmp,'Cove-Apps-Setup/data/install.sh'),'set -eu\ndir="$HOME/.local/opt/Cove-SteamOS"\nmkdir -p "$dir"\nfor f in Cove CovePlayer electron run.sh; do cp mock "$dir/$f"; done')
 write(path.join(tmp,'Cove-Apps-Setup/data/mock'),ok)
 write(path.join(tmp,'Cove-Setup/data/install.sh'),'set -eu\ndir="$HOME/.local/opt/Cove-Games"\nmkdir -p "$dir"\nfor f in Boostline Driftline libSDL3.so.0; do cp mock "$dir/$f"; done')
 write(path.join(tmp,'Cove-Setup/data/mock'),ok)
 const a=pack('Cove-Apps-Setup'),g=pack('Cove-Setup')
 const rows=[asset('apps','0.1.9',a),asset('games','0.3.6',g),asset('apps','0.1.10',a),{...asset('apps','0.2.0',a),draft:true}]
 const bad=asset('apps','1.0.0',a);bad.assets[0].browser_download_url='https://example.org/test'
 const missing=asset('games','1.2.3',g);delete missing.assets[0].digest
 assert.deepEqual(releases.select([bad,missing,asset('apps','0.3.00',a)]),{})
 const feed=releases.select(rows)
 assert.equal(feed.apps.version,'0.1.10')
 assert.equal(releases.plan(feed,'0.1.11',games)[0].newer,false)
 assert.equal(releases.plan(feed,'0.1.9',games)[1].optional,true)
 let corrupt=true
 global.fetch=async url=>new Response(url.startsWith('https://api.github.com/')?JSON.stringify(rows):url===feed.apps.url?corrupt?Buffer.alloc(a.length):a:g)
 write(path.join(root,'profile/test'),'saved')
 for(const f of ['Cove','CovePlayer','electron'])write(path.join(apps,f),old)
 for(const f of ['Boostline','Driftline','libSDL3.so.0'])write(path.join(games,f),old)
 const marker=()=>write(path.join(games,'.cove-version'),JSON.stringify({version:'0.3.5',digest:releases.hashes(games)}))
 marker()
 const notices=[]
 let stage=null
 const l=require('./lineup')(root,(...a)=>notices.push(a),()=>{},()=>{},'0.1.9',async dir=>{stage=dir})
 assert.ok((await l.check()).every(u=>u.newer))
 await l.install('apps')
 assert.ok(notices.some(n=>n[1]?.includes('Verification failed')))
 assert.equal(stage,null)
 const file=path.join(games,'Boostline')
 fs.copyFileSync('/bin/sleep',file)
 const proc=spawn(file,['10'])
 try{assert.ok(releases.running(games));await l.install('apps');assert.ok(notices.some(n=>n[1]?.includes('Close Boostline')))}
 finally{proc.kill();await require('node:events').once(proc,'exit')}
 write(file,old);marker()
 corrupt=false
 const swap=()=>{
  execFileSync('bash',['swap.sh','2147483646','CovePlayer'],{cwd:stage,env:{...process.env,HOME:root,PATH:tmp+':'+process.env.PATH}})
 }
 write(path.join(tmp,'kdialog'),'#!/bin/bash\nexit 0')
 await l.install('all')
 assert.equal(releases.installed(games),'0.3.6')
 assert.ok(stage)
 write(path.join(stage,'home/.local/opt/Cove-SteamOS/CovePlayer'),'#!/bin/bash\nexit 1')
 swap()
 assert.equal(fs.readFileSync(path.join(apps,'CovePlayer'),'utf8'),old)
 await l.install('apps');swap()
 assert.equal(fs.readFileSync(path.join(apps,'CovePlayer'),'utf8'),ok)
 assert.equal(fs.readFileSync(path.join(root,'profile/test'),'utf8'),'saved')
 console.log('PASS: versions, invalid assets, checksum failure, running game, update all, rollback, successful restart and saved data')
}
run().finally(()=>fs.rmSync(tmp,{recursive:true,force:true}))
