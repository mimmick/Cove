'use strict'
const fs=require('node:fs'),path=require('node:path'),os=require('node:os')
const {spawn,execFile}=require('node:child_process')
const exec=require('node:util').promisify(execFile)
const releases=require('./releases')
module.exports=function(root,send,win,refresh,version,restart){
 const dir=path.join(root,'.local/opt/Cove-Games')
 const games=['Boostline','Driftline'].map(name=>({name,id:'io.github.mimmick.'+name.toLowerCase(),game:true,storeGame:true}))
 const ready=g=>{try{fs.accessSync(path.join(dir,g.name),fs.constants.X_OK);return fs.existsSync(path.join(dir,'libSDL3.so.0'))}catch{return false}}
 const tiles=()=>games.map(g=>({...g,get:!ready(g),wide:true,icon:g.name+'.png'}))
 async function register(){
  if(!games.some(ready))return ''
  try{
   const {stdout}=await exec('python3',['-I',path.join(__dirname,'steam_games.py')],{env:{...process.env,HOME:root},timeout:15000})
   return ({added:'Added to Steam',ready:'Steam library ready',pending:'Exit Steam fully to finish adding games',retry:'Exit Steam and reopen Cove to add games', 'no-account':'Sign in to Steam and reopen Cove'})[stdout.trim()]||''
  }catch{return 'Steam setup unavailable. Check Python 3 and reopen Cove.'}
 }
 let busy=false,child,feed
 async function check(){
  if(busy)throw Error('Installation already in progress.')
  try{feed=await releases.check()}
  catch(e){
   if(releases.installed(dir))throw e
   feed=releases.bundled()
   feed.games.fallback=true
  }
  return releases.plan(feed,version,dir).map(u=>({...u,fallback:!!feed.games?.fallback}))
 }
 function ensureIdle(){
  if(child||releases.running(dir))throw Error('Close Boostline and Driftline before updating.')
 }
 async function install(id){
  if(busy)return send('toast','Installation already in progress')
  if(!feed)return send('toast','Check for updates first.')
  const jobs=releases.plan(feed,version,dir).reverse().filter(p=>id==='all'?p.newer:p.id===id&&(p.newer||p.optional))
  if(!jobs.length)return send('toast','No updates selected.')
  busy=true
  let stage,done=false,steamStatus=''
  try{
   ensureIdle()
   const opt=path.dirname(dir)
   await fs.promises.mkdir(opt,{recursive:true})
   for(const job of jobs){
    const u=feed[job.id]
    const target=path.join(opt,'Cove-SteamOS')
    if(job.id==='apps'&&(!fs.existsSync(path.join(target,'Cove'))||fs.lstatSync(target).isSymbolicLink()))throw Error('Run the desktop installer once before updating Cove.')
    stage=await fs.promises.mkdtemp(path.join(opt,'.cove-update-'))
    send('progress',u.label,0)
    const base=await releases.download(u,stage,n=>send('progress',u.label,n))
    ensureIdle()
    send('progress',u.label,101)
    const home=job.id==='games'?root:path.join(stage,'home')
    await exec('bash',['install.sh'],{cwd:base,env:{...process.env,HOME:home,XDG_DATA_HOME:path.join(home,'.local/share')}})
    if(job.id==='games'){
     if(!games.every(ready))throw Error('Game installation incomplete.')
     fs.writeFileSync(path.join(dir,'.cove-version'),JSON.stringify({version:u.version,digest:releases.hashes(dir)}))
     refresh();done=true;steamStatus=await register()
     await fs.promises.rm(stage,{recursive:true,force:true});stage=null
    }else{
     for(const f of ['Cove','CovePlayer','electron','run.sh'])fs.accessSync(path.join(home,'.local/opt/Cove-SteamOS',f),fs.constants.X_OK)
     await fs.promises.copyFile(path.join(__dirname,'swap.sh'),path.join(stage,'swap.sh'))
     await restart(stage)
     stage=null
     return
    }
   }
   send('toast','Games installed · '+(steamStatus||'Open Games to play'))
  }catch(e){
   const msg=e.code==='ENOSPC'?'Not enough free space.':e.message.length>125?'Installation failed. Check disk space and try again.':e.message
   send('toast',(done?'Games updated. Cove update failed. ':'')+msg)
  }finally{
   busy=false;send('progress','',100)
   if(stage)await fs.promises.rm(stage,{recursive:true,force:true})
  }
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
 return {register,tiles,check,launch,install,dir,isBusy:()=>busy}
}
