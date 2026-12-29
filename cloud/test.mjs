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

// v2: Drive version is a change marker, so an idle check never reads the file.
let v=1,reads=0,puts=0,doc=structuredClone(final);
const sendV=async(url,{method,body})=>{
 if(url.includes('alt=media')){reads++;return Response.json(doc)}
 if(method==='PATCH'){doc=JSON.parse(body);puts++;return Response.json({id:'file',version:String(++v)})}
 return Response.json({files:[{id:'file',version:String(v)}]})
};
const blank={schema:1,profiles:{main:{name:[0,'0'.repeat(32),'Home'],titles:{}}}};
const first=await syncDrive('example',blank,sendV,{v2:true,readOnly:true});
assert.equal(first.revision,'file:1');
const unchanged=await syncDrive('example',blank,sendV,{v2:true,readOnly:true,revision:first.revision});
assert.deepEqual(unchanged,{revision:'file:1',unchanged:true});assert.equal(reads,1);assert.equal(puts,0);
const edited=structuredClone(final);
record(edited.profiles.main,[{...t,episode:8}],a,100);
edited.profiles.main.avatar=[100,a,{symbol:'🎮',color:'#176e86',pattern:'rings'}];
const delta=await syncDrive('example',edited,sendV,{v2:true,revision:first.revision});
assert(delta.delta);assert.equal(delta.revision,'file:2');assert.equal(puts,1);
assert.deepEqual(delta.save.profiles.main.avatar,edited.profiles.main.avatar);
const other=await syncDrive('example',blank,sendV,{v2:true,readOnly:true,revision:'file:1'});
assert(!other.delta);assert.equal(other.save.profiles.main.titles[t.id].progress[2].episode,8);
assert.deepEqual(other.save.profiles.main.avatar,edited.profiles.main.avatar);
assert.deepEqual(merge(doc,blank).profiles.main.avatar,edited.profiles.main.avatar);
assert.throws(()=>clean({schema:1,profiles:{main:{...edited.profiles.main,avatar:[100,a,{symbol:'<script>',color:'#fff',pattern:'solid'}]}}}));
console.log('Revision-only checks, delta write, cross-device refresh and avatar validation passed');
