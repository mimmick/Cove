const fs=require('node:fs'),path=require('node:path')
const {FiltersEngine,Request}=require('@ghostery/adblocker')
const sources=[
 ['easylist','EasyList','https://easylist.to/easylist/easylist.txt'],
 ['easyprivacy','EasyPrivacy','https://easylist.to/easylist/easyprivacy.txt'],
 ['urlhaus','URLhaus · malicious domains','https://malware-filter.gitlab.io/malware-filter/urlhaus-filter-domains-online.txt'],
 ...['filters','privacy','badware','quick-fixes','unbreak'].map(id=>['ublock-'+id,'uBlock · '+id,'https://ublockorigin.github.io/uAssetsCDN/filters/'+id+'.min.txt'])
]
module.exports=function(data,settings,save,notify,session,top){
 const dir=path.join(data,'filters')
 fs.mkdirSync(dir,{recursive:true})
 const config=()=>({on:true,own:'',ids:['easylist','easyprivacy','urlhaus'],allowed:[],...settings()})
 const file=id=>path.join(dir,id+'.txt')
 const host=()=>{try{return new URL(top()).hostname}catch{return ''}}
 let engine,busy=false,again=false
 function build(){
  const s=config(),rules=[s.own]
  if(!s.on){engine=null;return}
  for(const [id] of sources)if(s.ids.includes(id)&&fs.existsSync(file(id)))rules.push(fs.readFileSync(file(id),'utf8'))
  engine=FiltersEngine.parse(rules.join('\n'),{loadCosmeticFilters:false})
 }
 function state(){
  const s=config()
  return {...s,open:s.allowed.includes(host()),usable:!!engine,lists:sources.map(([id,name])=>({id,name,on:s.ids.includes(id)}))}
 }
 async function update(force=false){
  if(!config().on)return
  if(busy){again ||= force;return}
  busy=true
  const failures=[]
  let changed=false
  for(const [id,name,url] of sources){
   if(!config().ids.includes(id))continue
   const f=file(id)
   if(!force&&fs.existsSync(f)&&Date.now()-fs.statSync(f).mtimeMs<345600000)continue
   try{
    const r=await fetch(url,{signal:AbortSignal.timeout(25000),redirect:'error'})
    if(!r.ok)throw Error(String(r.status))
    let n=0,parts=[]
    for await(const chunk of r.body){n+=chunk.length;if(n>12*1024*1024)throw Error('limit');parts.push(chunk)}
    let text=Buffer.concat(parts).toString().trim()
    if(id==='urlhaus'){
     const domains=text.split(/\r?\n/).filter(d=>/^[a-z0-9-]+(?:\.[a-z0-9-]+)+$/i.test(d))
     if(domains.length<10||!text.startsWith('#'))throw Error('format')
     text='! URLhaus\n'+domains.map(d=>'||'+d+'^').join('\n')
    }
    if(text.length<200||!/^(!|\[Adblock)/.test(text)||/<html/i.test(text.slice(0,400)))throw Error('format')
    fs.writeFileSync(f+'.new',text);fs.renameSync(f+'.new',f);changed=true
   }catch{failures.push(name)}
  }
  try{if(changed)build()}catch{failures.push('rule engine')}
  busy=false
  if(failures.length)notify('Could not refresh '+failures.join(', ')+'. Existing filters kept.')
  else if(force)notify('Filter lists updated')
  if(again){again=false;update(true)}
 }
 session.webRequest.onBeforeRequest({urls:['http://*/*','https://*/*']},(d,done)=>{
  let cancel=false
  try{if(engine&&d.resourceType!=='mainFrame'&&!config().allowed.includes(host()))
   cancel=engine.match(Request.fromRawDetails({url:d.url,sourceUrl:top()||d.referrer,type:d.resourceType})).match
  }catch{}
  done({cancel})
 })
 function handle(op,a){
  const s=config()
  if(op==='shield')return state()
  if(op==='shieldUpdate'){update(true);return}
  if(op==='shieldSite')s.allowed=a?[...new Set([...s.allowed,host()])]:s.allowed.filter(h=>h!==host())
  else if(op==='shieldOn')s.on=!!a
  else if(op==='shieldOwn')s.own=String(a).slice(0,200000)
  else if(op==='shieldLists')s.ids=sources.filter(([id])=>a.includes(id)).map(([id])=>id)
  else return
  save(s);build();update()
 }
 return {state,handle,update,build}
}
