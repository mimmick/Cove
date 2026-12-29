// Single-writer access per Google account is provided by Room. Don't replace a
// damaged, duplicated or newer schema file with a blank save.
import '../android-test/app/src/main/assets/save-format.js';
export async function syncDrive(access,incoming,send=fetch,options={}){
 const base='https://www.googleapis.com/drive/v3/files';
 const upload='https://www.googleapis.com/upload/drive/v3/files';
 const name='cove-my-list-v1.json';
 async function drive(url,method='GET',body,type='application/json'){
  let r;
  try{r=await send(url,{method,body,redirect:'error',headers:{Authorization:'Bearer '+access,'Content-Type':type}})}catch{throw Error('COVE-DRIVE-NETWORK')}
  if(!r.ok){
   const error=(await r.json().catch(()=>null))?.error;
   const reasons=[...(Array.isArray(error?.errors)?error.errors:[]),...(Array.isArray(error?.details)?error.details:[])].map(x=>x?.reason);
   const has=(...values)=>reasons.some(x=>values.includes(x));
   if(reasons.some(x=>['accessNotConfigured','SERVICE_DISABLED','API_DISABLED'].includes(x)))throw Error('COVE-DRIVE-API-DISABLED');
   if(r.status===401)throw Error('COVE-GOOGLE-GRANT');
   if(r.status===429||reasons.some(x=>['rateLimitExceeded','userRateLimitExceeded','dailyLimitExceeded','RATE_LIMIT_EXCEEDED'].includes(x)))throw Error('COVE-DRIVE-QUOTA');
   if(r.status===403){
    if(has('insufficientScopes','insufficientPermissions','ACCESS_TOKEN_SCOPE_INSUFFICIENT'))throw Error('COVE-DRIVE-SCOPE');
    if(has('storageQuotaExceeded','STORAGE_QUOTA_EXCEEDED'))throw Error('COVE-DRIVE-STORAGE');
    if(has('domainPolicy','domainPolicyViolation','ORG_RESTRICTION_VIOLATION','ACCESS_BLOCKED_BY_ADMIN'))throw Error('COVE-DRIVE-POLICY');
    if(has('appNotAuthorizedToFile','insufficientFilePermissions','notSupportedForAppDataFolderFiles'))throw Error('COVE-DRIVE-FILE-PERMISSION');
    if(has('accountDisabled','accountDeleted','accountUnverified'))throw Error('COVE-DRIVE-ACCOUNT');
    if(!error)throw Error('COVE-DRIVE-403-NONJSON');
    const operation=method==='POST'?'CREATE':method==='PATCH'?'UPDATE':url.includes('alt=media')?'READ':'LIST';
    throw Error('COVE-DRIVE-403-'+operation)
   }
   if(r.status===400)throw Error('COVE-DRIVE-REQUEST');
   throw Error('COVE-DRIVE-UPSTREAM')
  }
  try{return await r.json()}catch{throw Error('COVE-DRIVE-RESPONSE')}
 }
 const params=new URLSearchParams({spaces:'appDataFolder',q:"trashed = false and name = '"+name+"'",fields:'files(id,version),nextPageToken',pageSize:'2'});
 const files=await drive(base+'?'+params);
 if(!Array.isArray(files.files)||files.nextPageToken||files.files.length>1)throw Error('COVE-DRIVE-DUPLICATE');
 const id=files.files[0]?.id;
 const revision=f=>typeof f?.version==='string'&&/^\d+$/.test(f.version)&&typeof f.id==='string'?f.id+':'+f.version:null;
 const before=revision(files.files[0]);
 const matched=!!before&&options.revision===before;
 const empty=incoming.profiles.main;
 if(options.v2&&matched&&options.readOnly)return {revision:before,unchanged:true};
 const current=id?await drive(base+'/'+encodeURIComponent(id)+'?alt=media'):null;
 let save;
 try{save=id?globalThis.CoveSave.merge(current,incoming):globalThis.CoveSave.clean(incoming)}catch{throw Error('COVE-DRIVE-SAVE')}
 const text=JSON.stringify(save);
 if(new TextEncoder().encode(text).length>2900000)throw Error('COVE-DRIVE-SIZE');
 let after=before;
 if(!id){
  const boundary='cove_'+crypto.randomUUID();
  const part=v=>'--'+boundary+'\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n'+v+'\r\n';
  after=revision(await drive(upload+'?uploadType=multipart&fields=id,version','POST',part(JSON.stringify({name,parents:['appDataFolder']}))+part(text)+'--'+boundary+'--\r\n','multipart/related; boundary='+boundary))
 }else if(!globalThis.CoveSave.same(current,save)){
  after=revision(await drive(upload+'/'+encodeURIComponent(id)+'?uploadType=media&fields=id,version','PATCH',text))
 }
 if(options.v2&&matched&&after){
  // A matching revision proves untouched rows are already on the client.
  const main=save.profiles.main, titles={};
  for(const key of Object.keys(empty.titles))titles[key]=main.titles[key];
  return {revision:after,delta:true,save:{schema:1,profiles:{main:{...main,titles}}}};
 }
 return options.v2?{save,revision:after}:{save}
}
