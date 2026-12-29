// Single-writer access per Google account is provided by Room. Don't replace a
// damaged, duplicated or newer schema file with a blank save.
import '../android-test/app/src/main/assets/save-format.js';
export async function syncDrive(access,incoming,send=fetch){
 const base='https://www.googleapis.com/drive/v3/files';
 const upload='https://www.googleapis.com/upload/drive/v3/files';
 const name='cove-my-list-v1.json';
 async function drive(url,method='GET',body,type='application/json'){
  let r;
  try{r=await send(url,{method,body,redirect:'error',headers:{Authorization:'Bearer '+access,'Content-Type':type}})}catch{throw Error('COVE-DRIVE-NETWORK')}
  if(!r.ok){
   const error=(await r.json().catch(()=>({})))?.error;
   const reasons=[...(error?.errors||[]),...(error?.details||[])].map(x=>x?.reason);
   if(reasons.some(x=>['accessNotConfigured','SERVICE_DISABLED','API_DISABLED'].includes(x)))throw Error('COVE-DRIVE-API-DISABLED');
   if(r.status===401)throw Error('COVE-GOOGLE-GRANT');
   if(r.status===429||reasons.some(x=>['rateLimitExceeded','userRateLimitExceeded','dailyLimitExceeded','RATE_LIMIT_EXCEEDED'].includes(x)))throw Error('COVE-DRIVE-QUOTA');
   if(r.status===403)throw Error('COVE-DRIVE-PERMISSION');
   if(r.status===400)throw Error('COVE-DRIVE-REQUEST');
   throw Error('COVE-DRIVE-UPSTREAM')
  }
  try{return await r.json()}catch{throw Error('COVE-DRIVE-RESPONSE')}
 }
 const params=new URLSearchParams({spaces:'appDataFolder',q:"trashed = false and name = '"+name+"'",fields:'files(id),nextPageToken',pageSize:'2'});
 const files=await drive(base+'?'+params);
 if(!Array.isArray(files.files)||files.nextPageToken||files.files.length>1)throw Error('COVE-DRIVE-DUPLICATE');
 const id=files.files[0]?.id;
 const current=id?await drive(base+'/'+encodeURIComponent(id)+'?alt=media'):null;
 let save;
 try{save=id?globalThis.CoveSave.merge(current,incoming):globalThis.CoveSave.clean(incoming)}catch{throw Error('COVE-DRIVE-SAVE')}
 const text=JSON.stringify(save);
 if(new TextEncoder().encode(text).length>2900000)throw Error('COVE-DRIVE-SIZE');
 if(!id){
  const boundary='cove_'+crypto.randomUUID();
  const part=v=>'--'+boundary+'\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n'+v+'\r\n';
  await drive(upload+'?uploadType=multipart','POST',part(JSON.stringify({name,parents:['appDataFolder']}))+part(text)+'--'+boundary+'--\r\n','multipart/related; boundary='+boundary)
 }else if(!globalThis.CoveSave.same(current,save)){
  await drive(upload+'/'+encodeURIComponent(id)+'?uploadType=media','PATCH',text)
 }
 return {save}
}
