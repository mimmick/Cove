// Portable data only. Each field group has an independent revision, so renaming a
// title on TV cannot rewind the episode selected on PC. A removal is a revision too.
globalThis.CoveSave=(()=>{
 const id=/^tt\d{5,12}$/, device=/^[a-f0-9]{32}$/;
 const fields={info:['name','type','year','originalName'],progress:['season','episode','watched','activity'],options:['group','pinned','hideHome']};
 const symbols=['initial','★','●','◆','♥','☀','☾','♬','⚡','♟','✿','✦','▲','■','✚','☁','☕','♠','☘','∞','☺','✈','⚑','🎮','🎬','🦊','🐱','🐻','🐲','🌊','🌙','🌿'];
 const colors=['#563f94','#176e86','#257357','#913760','#9b4b22','#47556d','#a33c43','#4559a4','#796124','#2e4059','#752f9d','#147b79'];
 const patterns=['solid','gradient','rings','stripes'];
 const avatarDefault={symbol:'initial',color:colors[0],pattern:'gradient'};
 const same=(a,b)=>JSON.stringify(a)===JSON.stringify(b);
 function check(ok){if(!ok)throw Error('Invalid Cove save')}
 function pick(t,keys){
  const out={};
  for(const k of keys)if(['string','number','boolean'].includes(typeof t[k]))out[k]=t[k];
  return out
 }
 function latest(a,b){
  if(!a||!b)return a||b;
  return a[0]!==b[0]?(a[0]>b[0]?a:b):a[1]!==b[1]?(a[1]>b[1]?a:b):(JSON.stringify(a)>JSON.stringify(b)?a:b)
 }
 function stamp(a){
  check(Array.isArray(a)&&a.length===3&&Number.isSafeInteger(a[0])&&a[0]>=0&&typeof a[1]==='string'&&device.test(a[1]));
  return a
 }
 function clean(s){
  check(s?.schema===1&&s.profiles?.main&&Object.keys(s.profiles).length<=100);
  const profiles={};
  for(const [key,p] of Object.entries(s.profiles)){
   check(key==='main'||device.test(key));
   const name=stamp(p.name);
   check(typeof name[2]==='string'&&name[2].length>0&&name[2].length<=40);
   const titles={};
   check(p.titles&&typeof p.titles==='object'&&!Array.isArray(p.titles));
   for(const [key,t] of Object.entries(p.titles)){
    check(id.test(key)&&typeof stamp(t.present)[2]==='boolean');
    const row=titles[key]={present:t.present};
    for(const [k,keys] of Object.entries(fields)){
     const [at,d,v]=stamp(t[k]);
     check(v&&typeof v==='object'&&!Array.isArray(v));
     const data=pick(v,keys);
     for(const value of Object.values(data))check(typeof value!=='string'||value.length<=512);
     row[k]=[at,d,data]
    }
    const info=row.info[2],progress=row.progress[2];
    check(typeof info.name==='string'&&info.name.length>0&&['series','movie'].includes(info.type));
    check(!('watched' in progress)||typeof progress.watched==='boolean');
    for(const k of ['pinned','hideHome'])check(!(k in row.options[2])||typeof row.options[2][k]==='boolean');
    check(!('group' in row.options[2])||typeof row.options[2].group==='string');
    for(const k of ['episode','season','activity'])if(k in progress)check(Number.isSafeInteger(progress[k])&&progress[k]>=0);
   }
   profiles[key]={name,titles};
   if(p.avatar!==undefined){
    const [at,d,v]=stamp(p.avatar);
    check(v&&symbols.includes(v.symbol)&&colors.includes(v.color)&&patterns.includes(v.pattern));
    profiles[key].avatar=[at,d,{symbol:v.symbol,color:v.color,pattern:v.pattern}]
   }
  }
  return {schema:1,profiles}
 }
 function merge(first,second){
  const out=clean(first);
  for(const [key,p] of Object.entries(clean(second).profiles)){
   const target=out.profiles[key]||={name:p.name,titles:{}};
   target.name=latest(target.name,p.name);
   if(p.avatar)target.avatar=latest(target.avatar,p.avatar);
   for(const [id,t] of Object.entries(p.titles)){
    const current=target.titles[id]||={};
    for(const k of Object.keys(t))current[k]=latest(current[k],t[k])
   }
  }
  return out
 }
 function record(p,list,d,now,migrate=false){
  const left=new Set(Object.keys(p.titles));
  let changed=false;
  for(const t of list){
   if(!id.test(t.id)||!['series','movie'].includes(t.type))continue;
   left.delete(t.id);
   const row=p.titles[t.id]||={},add=!row.present?.[2];
   const at=migrate?Math.max(t.activity||0,t.updated||0):now;
   if(add){row.present=[Math.max(at,(row.present?.[0]||0)+1),d,true];changed=true}
   for(const [k,keys] of Object.entries(fields)){
    const v=pick(t,keys);
    if(add||!same(v,row[k]?.[2])){
     row[k]=[Math.max(at,(row[k]?.[0]||0)+1),d,v];
     changed=true
    }
   }
  }
  for(const key of left){
   const row=p.titles[key];
   if(row.present[2]){row.present=[Math.max(now,row.present[0]+1),d,false];changed=true}
  }
  return changed
 }
 function list(p,local){
  const existing=new Map(local.map(t=>[t.id,t])),out=[];
  for(const [id,row] of Object.entries(p.titles)){
   if(!row.present[2])continue;
   const t={seasons:{},url:'',...existing.get(id),id};
   for(const [k,keys] of Object.entries(fields)){
    for(const key of keys)delete t[key];
    Object.assign(t,row[k][2])
   }
   if(t.type==='series'){t.season??=1;t.episode??=1}
   t.updated=Math.max(t.updated||0,row.info[0]);
   out.push(t)
  }
  return out
 }
 return {clean,merge,record,list,same,symbols,colors,patterns,avatarDefault}
})();
