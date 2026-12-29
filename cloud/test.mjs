import assert from 'node:assert/strict';
import '../android-test/app/src/main/assets/save-format.js';
const {merge,record,list,clean}=globalThis.CoveSave;
const a='a'.repeat(32),b='b'.repeat(32);
const s={schema:1,profiles:{main:{name:[0,a,'Home'],titles:{}}}};
const t={id:'tt1234567',name:'Example',type:'series',season:1,episode:1,url:'https://private.example/',placed:'secret',matches:['secret'],activity:1};
record(s.profiles.main,[t],a,1);
assert(!JSON.stringify(s).includes('secret'));
assert(!JSON.stringify(s).includes('private'));
const pc=structuredClone(s),tv=structuredClone(s);
record(pc.profiles.main,[{...t,episode:4}],a,3);
record(tv.profiles.main,[{...t,group:'Family'}],b,4);
const final=merge(pc,tv);
assert.deepEqual(final,merge(tv,pc));
assert.deepEqual(merge(final,final),final);
const [title]=list(final.profiles.main,[t]);
assert.equal(title.url,t.url);
assert.equal(title.group,'Family');
assert.equal(title.episode,4);
assert.equal(list(final.profiles.main,[])[0].url,'');
record(pc.profiles.main,[],a,6);
assert.equal(list(merge(pc,final).profiles.main,[]).length,0);
record(pc.profiles.main,[t],a,7);
assert.equal(list(merge(pc,final).profiles.main,[])[0].episode,1);
assert.throws(()=>clean({schema:2,profiles:s.profiles}));
console.log('Profile save merge, removal, re-add and private field checks passed');

// The Drive adapter must not create duplicates or overwrite corrupt data.
const {syncDrive}=await import('./drive.mjs');
let remote=null,writes=0,duplicate=false;
const send=async (url,{method,body,headers})=>{
 assert.equal(headers.Authorization,'Bearer example');
 if(url.includes('uploadType=multipart')){
  assert.equal(method,'POST');
  const [metadata,payload]=body.split('Content-Type: application/json; charset=UTF-8\r\n\r\n').slice(1).map(v=>JSON.parse(v.split('\r\n--')[0]));
  assert.deepEqual(metadata.parents,['appDataFolder']);remote=payload;writes++;
 }else if(url.includes('uploadType=media')){
  assert.equal(method,'PATCH');remote=JSON.parse(body);writes++;
 }else if(url.includes('alt=media'))return Response.json(remote);
 else return Response.json({files:duplicate?[{id:'one'},{id:'two'}]:remote===null?[]:[{id:'one'}]});
 return Response.json({id:'one'})
};
await syncDrive('example',s,send);assert.equal(writes,1);
await syncDrive('example',s,send);assert.equal(writes,1);
const cloud=await syncDrive('example',tv,send);assert.equal(writes,2);
assert.equal(list(cloud.save.profiles.main,[])[0].group,'Family');
duplicate=true;await assert.rejects(syncDrive('example',s,send));duplicate=false;
remote={schema:99};await assert.rejects(syncDrive('example',s,send));assert.equal(writes,2);
console.log('Drive create, no-op, merge, duplicate and newer-schema protection passed');
for(const [status,reason,code] of [
 [403,'SERVICE_DISABLED','COVE-DRIVE-API-DISABLED'],
 [403,'insufficientPermissions','COVE-DRIVE-SCOPE'],
 [403,'storageQuotaExceeded','COVE-DRIVE-STORAGE'],
 [403,'domainPolicy','COVE-DRIVE-POLICY'],
 [403,'appNotAuthorizedToFile','COVE-DRIVE-FILE-PERMISSION'],
 [403,'accountDisabled','COVE-DRIVE-ACCOUNT'],
 [403,'forbidden','COVE-DRIVE-403-LIST'],
 [429,'rateLimitExceeded','COVE-DRIVE-QUOTA'],
 [401,'authError','COVE-GOOGLE-GRANT'],
 [400,'invalid','COVE-DRIVE-REQUEST']
]){
 await assert.rejects(syncDrive('example',s,async()=>Response.json({error:{details:[{reason}],message:'private'}},{status})),{message:code})
}
await assert.rejects(syncDrive('example',s,async()=>{throw Error('private')}),{message:'COVE-DRIVE-NETWORK'});
console.log('Drive errors classified without exposing response bodies or credentials');
await import('./test-worker.mjs');
