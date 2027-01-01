'use strict'
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto')
const {pipeline}=require('node:stream/promises')
const {Transform}=require('node:stream')
const {execFile}=require('node:child_process')
const exec=require('node:util').promisify(execFile)
const repo='mimmick/Cove'
const valid=/^(0|[1-9]\d{0,7})\.(0|[1-9]\d{0,7})\.(0|[1-9]\d{0,7})$/
const labels={apps:'Cove + Cove Player',games:'Boostline + Driftline'}
function newer(v,old){
 const a=v.split('.'),b=old.split('.')
 for(let i=0;i<3;i++)if(+a[i]!==+b[i])return +a[i]>+b[i]
 return false
}
function select(rows){
 const result={}
 for(const r of rows){
  const m=/^steamos-(apps|games)-v(.+)$/.exec(r.tag_name)
  if(!m||r.draft||!valid.test(m[2]))continue
  const [,id,version]=m
  const name='Cove-'+(id==='games'?'Games-':'')+'SteamOS-'+version+'-Setup.tar.gz'
  const url='https://github.com/'+repo+'/releases/download/'+r.tag_name+'/'+name
  const asset=r.assets?.find(a=>a.name===name&&a.state==='uploaded'&&a.browser_download_url===url)
  if(!asset||!Number.isSafeInteger(asset.size)||asset.size<1||asset.size>(id==='apps'?450:100)*1048576||
    !/^sha256:[a-f0-9]{64}$/.test(asset.digest))continue
  if(!result[id]||newer(version,result[id].version))
   result[id]={id,version,label:labels[id],url,size:asset.size,sha:asset.digest.slice(7),preview:!!r.prerelease}
 }
 return result
}
let pending,last
async function check(){
 if(last&&Date.now()-last.at<30000)return last.value
 if(!pending)pending=(async()=>{
  const found=[],signal=AbortSignal.timeout(30000)
  for(let n=1;n<=10;n++){
   const r=await fetch('https://api.github.com/repos/'+repo+'/releases?per_page=30&page='+n,
    {redirect:'error',signal,headers:{'User-Agent':'Cove-SteamOS','Accept':'application/vnd.github+json'}})
   if(!r.ok)throw Error(r.status===403||r.status===429?'GitHub is limiting checks. Try again later.':'Update service unavailable.')
   const rows=await r.json()
   for(const row of rows)if(row.tag_name?.startsWith('steamos-'))found.push(row)
   const value=select(found)
   if(value.apps&&value.games||rows.length<30){last={value,at:Date.now()};return value}
  }
  return select(found)
 })().finally(()=>pending=null)
 return pending
}
async function download(u,folder,progress){
 let url=u.url,r
 const signal=AbortSignal.timeout(600000)
 for(let redirects=0;redirects<=4;redirects++){
  const parsed=new URL(url)
  if(parsed.protocol!=='https:'||!['github.com','release-assets.githubusercontent.com','objects.githubusercontent.com'].includes(parsed.host))throw Error('Unexpected download host.')
  r=await fetch(url,{redirect:'manual',signal})
  if(r.status===200)break
  if(![301,302,303,307,308].includes(r.status)||!r.headers.get('location'))break
  url=new URL(r.headers.get('location'),url).href
  await r.body?.cancel()
 }
 if(r.status!==200)throw Error('Download unavailable. Check your connection.')
 let n=0,last=-1
 const hash=crypto.createHash('sha256'),file=path.join(folder,'setup.tar.gz')
 await pipeline(r.body,new Transform({transform(chunk,enc,next){
  n+=chunk.length
  if(n>u.size)return next(Error('Unexpected download size.'))
  hash.update(chunk)
  const pct=Math.floor(n*99/u.size)
  if(pct!==last){last=pct;progress(pct)}
  next(null,chunk)
 }}),fs.createWriteStream(file,{flags:'wx',mode:0o600}))
 if(n!==u.size||hash.digest('hex')!==u.sha)throw Error('Verification failed. The download was discarded.')
 await exec('tar',['--no-same-owner','-xzf',file],{cwd:folder})
 await fs.promises.unlink(file)
 const base=path.join(folder,u.id==='games'?'Cove-Setup':'Cove-Apps-Setup','data')
 if(u.id==='apps'){
  const pkg=JSON.parse(await fs.promises.readFile(path.join(base,'resources/app/package.json'),'utf8'))
  if(pkg.name!=='cove-steamos'||pkg.version!==u.version)throw Error('Incorrect application version.')
 }
 return base
}
const names=['Boostline','Driftline']
function hashes(dir){
 return names.map(name=>crypto.createHash('sha256').update(fs.readFileSync(path.join(dir,name))).digest('hex')).join(':')
}
function installed(dir){
 if(!names.every(n=>fs.existsSync(path.join(dir,n)))||!fs.existsSync(path.join(dir,"libSDL3.so.0")))return ''
 try{
  const digest=hashes(dir)
  if(digest==='6faf3bfa98b328447f086ba4a4a7a14a5acd857c0ee10a0cace99838c47bcc0a:991f6cafad476e278050cd427593f4265276e1aae1ffbaffcf83764d2c653dac'&&!fs.existsSync(path.join(dir,".cove-version")))return "0.3.5"
  if(digest==='752b8e6fe0384a4325cc094e6dee4c2a603d62569c57068215b8f5241e12c82b:79a42666388ea4c1a656bd8e52504bc429fbeeae0bc22c795f1969d316019abb'&&!fs.existsSync(path.join(dir,".cove-version")))return "0.3.6"
  const marker=JSON.parse(fs.readFileSync(path.join(dir,'.cove-version'),'utf8'))
  if(marker.digest===digest&&valid.test(marker.version))return marker.version
 }catch{}
 return 'Unknown'
}
function running(dir){
 const files=names.map(n=>path.join(dir,n))
 return fs.readdirSync('/proc').some(pid=>{
  if(!/^\d+$/.test(pid))return false
  try{return files.includes(fs.readlinkSync('/proc/'+pid+'/exe'))}catch{return false}
 })
}
function plan(feed,version,dir){
 const current={apps:version,games:installed(dir)}
 return Object.keys(labels).map(id=>{
  const u=feed[id],old=current[id]
  return {id,label:labels[id],version:u?.version,installed:old,size:u?.size,preview:u?.preview,
   newer:!!(u&&valid.test(old)&&newer(u.version,old)),optional:!!(u&&!old)}
 })
}
function bundled(){
 const tag='steamos-games-v0.3.6',name='Cove-Games-SteamOS-0.3.6-Setup.tar.gz'
 return select([{tag_name:tag,prerelease:true,assets:[{name,state:'uploaded',size:3524536,
  browser_download_url:'https://github.com/'+repo+'/releases/download/'+tag+'/'+name,
  digest:'sha256:29491b116063e593b4ba7824900d93e2cbefdfd1c96a3133dc6e3b38ef5928dd'}]}])
}
module.exports={check,bundled,select,download,plan,hashes,installed,running}
