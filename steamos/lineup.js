'use strict'
const fs=require('node:fs'),path=require('node:path'),os=require('node:os')
const {spawn,execFile}=require('node:child_process')
const exec=require('node:util').promisify(execFile)
const url='https://github.com/mimmick/Cove/releases/download/steamos-games-v0.3.5/Cove-Games-SteamOS-0.3.5-Setup.tar.gz'
const digest='20b4dd2ca08ee5f03c162b17ab37c728c333bfed4670cf67e3a21399fbd99b4a'
module.exports=function(root,send,win,refresh){
 const dir=path.join(root,'.local/opt/Cove-Games')
 const games=['Boostline','Driftline'].map(name=>({name,id:'io.github.mimmick.'+name.toLowerCase(),game:true,storeGame:true}))
 const ready=g=>{try{fs.accessSync(path.join(dir,g.name),fs.constants.X_OK);return fs.existsSync(path.join(dir,'libSDL3.so.0'))}catch{return false}}
 const tiles=()=>games.map(g=>({...g,get:!ready(g),icon:ready(g)?'art://steam/'+g.name:''}))
 const offers=()=>games.map(g=>({...g,label:g.name,installed:ready(g)?'0.3.5':'',version:'0.3.5',size:3522043,beta:true}))
 let busy=false,child
 async function install(id){
  if(!games.some(g=>g.id===id))return
  if(busy||child)return send('toast',busy?'Download already in progress':'Close the game first')
  busy=true
  let tmp
  try{
   tmp=await fs.promises.mkdtemp(path.join(os.tmpdir(),'cove-lineup-'))
   send('progress','The Line-Up',0)
   const r=await fetch(url,{signal:AbortSignal.timeout(90000)})
   if(!r.ok||!r.url.startsWith('https://'))throw Error('Download failed')
   const chunks=[];let size=0,progress=0
   for await(const chunk of r.body){
    size+=chunk.length
    if(size>3522043)throw Error('Unexpected download size')
    chunks.push(chunk)
    const n=Math.floor(size*99/3522043)
    if(n>=progress+3){progress=n;send('progress','The Line-Up',n)}
   }
   const bytes=Buffer.concat(chunks)
   if(require('node:crypto').createHash('sha256').update(bytes).digest('hex')!==digest)throw Error('Verification failed')
   send('progress','The Line-Up',101)
   await fs.promises.writeFile(path.join(tmp,'games.tgz'),bytes)
   await exec('tar',['xzf','games.tgz'],{cwd:tmp})
   await exec('bash',['Cove-Setup/data/install.sh'],{cwd:tmp,env:{...process.env,HOME:root,XDG_DATA_HOME:path.join(root,'.local/share')}})
   if(!games.every(ready))throw Error('Incomplete installation')
   refresh()
   send('toast','Boostline and Driftline installed · Open Games to play')
  }catch(e){send('toast','The Line-Up could not be installed. Check connection and disk space.');console.warn('Line-Up:',e.message)}
  finally{busy=false;send('progress','',100);if(tmp)await fs.promises.rm(tmp,{recursive:true,force:true})}
 }
 function launch(id){
  const g=games.find(g=>g.id===id)
  if(!g)return false
  if(!ready(g)){send('get',id);return true}
  if(child||busy)return true
  const env={...process.env}
  child=spawn(path.join(dir,g.name),[],{cwd:dir,env,stdio:'ignore'})
  child.once('spawn',()=>win().hide())
  child.once('error',()=>send('toast','Unable to start '+g.name))
  child.once('close',code=>{child=null;if(!win().isDestroyed()){win().show();win().focus();if(code)send('toast',g.name+' stopped unexpectedly')}})
  return true
 }
 return {tiles,offers,launch,install,dir}
}
