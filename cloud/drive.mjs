// Single-writer access per Google account is provided by Room. Don't replace a
// damaged, duplicated or newer schema file with a blank save.
import '../android-test/app/src/main/assets/save-format.js';
export async function syncDrive(access,incoming,send=fetch){
 const base='https://www.googleapis.com/drive/v3/files';
 const upload='https://www.googleapis.com/upload/drive/v3/files';
 const name='cove-my-list-v1.json';
 async function drive(url,method='GET',body,type='application/json'){
  const r=await send(url,{method,body,redirect:'error',headers:{Authorization:'Bearer '+access,'Content-Type':type}});
  if(!r.ok)throw Error('Drive');
  return r.json()
 }
 const params=new URLSearchParams({spaces:'appDataFolder',q:"trashed = false and name = '"+name+"'",fields:'files(id),nextPageToken',pageSize:'2'});
 const files=await drive(base+'?'+params);
 if(!Array.isArray(files.files)||files.nextPageToken||files.files.length>1)throw Error('Ambiguous save');
 const id=files.files[0]?.id;
 const current=id?await drive(base+'/'+encodeURIComponent(id)+'?alt=media'):null;
 const save=id?globalThis.CoveSave.merge(current,incoming):globalThis.CoveSave.clean(incoming);
 const text=JSON.stringify(save);
 if(new TextEncoder().encode(text).length>2900000)throw Error('Too large');
 if(!id){
  const boundary='cove_'+crypto.randomUUID();
  const part=v=>'--'+boundary+'\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n'+v+'\r\n';
  await drive(upload+'?uploadType=multipart','POST',part(JSON.stringify({name,parents:['appDataFolder']}))+part(text)+'--'+boundary+'--\r\n','multipart/related; boundary='+boundary)
 }else if(!globalThis.CoveSave.same(current,save)){
  await drive(upload+'/'+encodeURIComponent(id)+'?uploadType=media','PATCH',text)
 }
 return {save}
}
