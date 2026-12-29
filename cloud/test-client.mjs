// Exercise the exact shared launcher profile controller against a fake native
// store and a fake sync transport. No credentials, network, or browser needed.
import assert from 'node:assert/strict';
import vm from 'node:vm';
import fs from 'node:fs';
const assets=new URL('../android-test/app/src/main/assets/',import.meta.url);
const scripts=['save-format.js','profiles.js'].map(f=>fs.readFileSync(new URL(f,assets),'utf8'));
const original={id:'tt1234567',type:'series',name:'Test',season:1,episode:2,activity:1,url:'https://private.example/path'};
let titles=JSON.stringify([original]),state='',reloaded=0,requests=[],timer=[],interval,notices=[],browserOpens=0;
const native={
 library:()=>titles,profileState:()=>state,
 profileApply:(s,t)=>{state=s;titles=t;return true},
 profileCloud:(op,host,body)=>{requests.push({op,host,body:JSON.parse(body)});return true},
 profileForget:()=>true,profileInput:()=>{},profileSignIn:()=>{browserOpens++;return true}
};
function boot(){
 interval=()=>{};
 const c=vm.createContext({window:{Cove:native,addEventListener(){}},crypto,navigator:{onLine:true},tab:6,
  menu:null,opt:0,editor:null,editLook:null,studio:null,banner:-1,
  setTimeout:(fn,ms)=>{if(ms>0){interval=fn;return 1}timer.push(fn);return 2},clearTimeout:id=>{if(id===1)interval=()=>{}},setInterval:()=>{},
  location:{reload(){reloaded++}},dialog(){},render(){},toast:x=>notices.push(x),
  myList:{profileChanged(){}}});
 scripts.forEach(s=>vm.runInContext(s,c));
 const run=s=>vm.runInContext(s,c);
 run('CoveProfiles.start()');return run
}
let run=boot();
assert.equal(JSON.parse(state).save.profiles.main.titles[original.id].progress[2].episode,2);
assert.equal(JSON.parse(state).active,'main');
function click(label){
 run('CoveProfiles.open()');choose(label)
}
function choose(label){
 run(`menu.find(x=>x[0]===${JSON.stringify(label)})[1]();menu=null`);
 while(timer.length)timer.shift()();
}
function confirm(){
 run("menu.find(x=>x[0]==='Switch profile')[1]();menu=null");
 while(timer.length)timer.shift()()
}
click('Create profile');run("CoveProfiles.input('Guest')");confirm();
assert.equal(reloaded,1);
assert.deepEqual(JSON.parse(titles),[]);
assert.equal(JSON.parse(state).local.main[0].url,original.url);
run=boot();assert.equal(run('CoveProfiles.name()'),'Guest');
click('Switch to Home');confirm();run=boot();
assert.deepEqual(JSON.parse(titles),[original]);
titles=JSON.stringify([{...original,episode:3}]);run('CoveProfiles.touch()');
assert.equal(JSON.parse(state).save.profiles.main.titles[original.id].progress[2].episode,3);
click('Connect Google Drive');
assert(run("menu.note.includes('https://cove-sync.the-lineup.workers.dev')"));
choose('Open sign-in in your PC browser');assert.equal(browserOpens,1);
choose('Enter pairing code');run("CoveProfiles.input('untrusted.ABCDEFGHJKLM')");
assert.equal(requests.length,0);
click('Connect Google Drive');choose('Enter pairing code');run("CoveProfiles.input('abcdefghijkl')");
assert.equal(requests.at(-1).op,'claim');
assert.equal(requests.at(-1).host,'the-lineup');
assert.equal(requests.at(-1).body.code,'ABCDEFGHIJKL');
const owner='a'.repeat(43);
run(`CoveProfiles.result('claim',{host:'the-lineup',owner:'${owner}'})`);
interval();assert.equal(requests.at(-1).op,'claim');
click('Enable automatic merging');choose('Enable two-way merge');
run('menu=null');
interval();assert.equal(requests.at(-1).op,'sync');
assert(!JSON.stringify(requests.at(-1)).includes('private.example'));
const cloud=JSON.parse(JSON.stringify(requests.at(-1).body.save));
cloud.profiles.main.titles[original.id].progress=[Date.now()+100,'b'.repeat(32),{season:2,episode:5,activity:2}];
run('tab=7');run(`CoveProfiles.result('sync',{save:${JSON.stringify(cloud)}})`);
assert.equal(JSON.parse(titles)[0].episode,3);
run('tab=6');interval();
assert.equal(JSON.parse(titles)[0].episode,5);
assert.equal(JSON.parse(titles)[0].url,original.url);
click('Disconnect (keep local lists)');assert.equal(JSON.parse(state).connected,false);
assert.equal(JSON.parse(titles)[0].episode,5);
click('Connect Google Drive');choose('Enter pairing code');run("CoveProfiles.input('the-lineup.ABCDEFGHJKLM')");
assert.equal(requests.at(-1).op,'claim');
assert.equal(requests.at(-1).host,'the-lineup');
assert.equal(requests.at(-1).body.code,'ABCDEFGHJKLM');
console.log('Client migration, switch, restart, offline revision, trusted endpoint, short/full code pairing, deferred sync and disconnect passed');

await import('../android-test/tests/profiles.cjs');

// An older household can restart on a guest profile. Keep its token on Home.
const guest=Object.keys(JSON.parse(state).save.profiles).find(k=>k!=='main');
const legacy=JSON.parse(state);
delete legacy.links;
legacy.active=guest;legacy.connected=true;legacy.autoMerge=false;
legacy.local.main=JSON.parse(titles);titles='[]';state=JSON.stringify(legacy);
run=boot();assert.equal(run('CoveProfiles.name()'),'Guest');
native.profileCloud=(op,host,body,slot,nonce)=>{requests.push({op,host,body:JSON.parse(body),slot,nonce});return true};
const guestOwner='g'.repeat(43);
click('Connect Google Drive');choose('Enter pairing code');run("CoveProfiles.input('ABCDEFGHIJKL')");
assert.equal(requests.at(-1).slot,guest);
assert.equal(requests.at(-1).body.owner,'');
run(`CoveProfiles.result('claim',{host:'the-lineup',owner:'${guestOwner}'},'stale')`);
assert(!JSON.parse(state).connected);
run(`CoveProfiles.result('claim',{host:'the-lineup',owner:'${guestOwner}'},'${requests.at(-1).nonce}')`);
click('Enable automatic merging');choose('Enable two-way merge');
titles=JSON.stringify([{id:'tt98765',type:'movie',name:'Private guest film'}]);
run('CoveProfiles.touch()');
click('Switch to Home');confirm();run=boot();
assert.equal(JSON.parse(state).owner,owner);
assert.equal(JSON.parse(state).autoMerge,false);
const watch=()=>run(`CoveProfiles.together('${original.id}','${guest}')`);
function episode(n){
 titles=JSON.stringify([{...JSON.parse(titles)[0],episode:n,group:'private group',pinned:true,activity:n+30}]);
 run('CoveProfiles.touch()')
}
watch();run('navigator.onLine=false');episode(6);
const guestList=()=>JSON.parse(state).local[guest];
assert.equal(guestList().length,2);
const shared=()=>guestList().find(t=>t.id===original.id);
assert.equal(shared().episode,6);
assert(!shared().url&&!shared().group&&!shared().pinned);
episode(3);assert.equal(shared().episode,6);
run('CoveProfiles.together()');episode(7);assert.equal(shared().episode,6);
watch();run=boot();assert.equal(run('CoveProfiles.watching()'),null);
interval();
const req=requests.at(-1);
assert.equal(req.slot,guest);assert.equal(req.body.owner,guestOwner);
assert.deepEqual(Object.keys(req.body.save.profiles),['main']);
assert(!JSON.stringify(req.body).includes('private.example'));
assert(req.body.save.profiles.main.titles.tt98765);
run(`CoveProfiles.result('sync',{save:${JSON.stringify(req.body.save)}},'${req.nonce}')`);
assert.equal(JSON.parse(titles).length,1);
assert.equal(JSON.parse(titles)[0].episode,7);
click('Enable automatic merging');choose('Enable two-way merge');run('menu=null');interval();
const homeRequest=requests.at(-1);
assert.equal(homeRequest.slot,'main');assert.equal(homeRequest.body.owner,owner);
assert(!JSON.stringify(homeRequest.body).includes('tt98765'));
const household=structuredClone(homeRequest.body.save);
household.profiles[guest]=household.profiles.main;
run(`CoveProfiles.result('sync',{save:${JSON.stringify(household)}},'${homeRequest.nonce}')`);
assert.equal(shared().episode,6);
let forgotten;
native.profileForget=slot=>{forgotten=slot;return true};
click('Disconnect (keep local lists)');assert.equal(forgotten,'main');
assert(JSON.parse(state).links[guest].connected);
console.log('PASS separate accounts, offline tandem progress, privacy, stale responses, legacy migration and disconnect');

// Drive v2: a returning device checks a revision, sends only modified titles,
// and keeps edits made while a request was in flight.
let now=100000,scheduled=null,wire=[],commits=0;
const token='a'.repeat(32),remoteOwner='b'.repeat(43);
const second={id:'tt98765',type:'movie',name:'Other'};
let records=[original,second],profile={device:token,active:'main',local:{},links:{},save:{schema:1,profiles:{main:{name:[0,token,'Home'],titles:{}}}},connected:true,autoMerge:true,host:'the-lineup',owner:remoteOwner};
const f=new vm.Script(scripts[0]+';globalThis.CoveSave');
const client=vm.createContext({crypto,navigator:{onLine:true},tab:7,menu:null,opt:0,editor:false,editLook:false,studio:false,banner:-1,
 Date:class extends Date{static now(){return now}},
 setTimeout:(fn,ms)=>{if(ms>0)scheduled={fn,at:now+ms};else fn();return 1},clearTimeout:()=>{scheduled=null},
 window:{addEventListener(){},Cove:{library:()=>JSON.stringify(records),profileState:()=>JSON.stringify(profile),
 profileApply:(s,t)=>{profile=JSON.parse(s);records=JSON.parse(t);commits++;return true},
 profileCloud:(op,host,body,key,nonce)=>{wire.push({op,body:JSON.parse(body),nonce});return true}}},
 myList:{syncSafe:()=>true,cloudChanged(){}},toast(){},render(){},dialog(){}});
f.runInContext(client);vm.runInContext(scripts[1],client);
const c=s=>vm.runInContext(s,client);
const tick=()=>{assert(scheduled);const {fn,at}=scheduled;scheduled=null;now=at;fn()};
const reply=r=>c('CoveProfiles.result("sync",'+JSON.stringify(r)+','+JSON.stringify(wire.at(-1).nonce)+')');
c('CoveProfiles.start()');tick();assert.equal(wire.length,1);
reply({revision:'file:1',save:wire[0].body.save});assert.equal(profile.revision,'file:1');
assert.equal(profile.dirty,false);
c('CoveProfiles.visibility(false)');assert.equal(scheduled,null);assert.equal(wire.length,1);
now+=300000;c('CoveProfiles.visibility(true)');tick();
assert.equal(wire.at(-1).body.readOnly,true);assert.deepEqual(wire.at(-1).body.save.profiles.main.titles,{});
const count=commits;reply({revision:'file:1',unchanged:true});assert.equal(commits,count);
records[0].episode=3;c('CoveProfiles.touch()');tick();
const changes=wire.at(-1).body;assert.deepEqual(Object.keys(changes.save.profiles.main.titles),[original.id]);
records[0].episode=4;c('CoveProfiles.touch()');
reply({revision:'file:2',delta:true,save:changes.save});assert.equal(records[0].episode,4);assert(profile.dirty);
tick();assert.equal(wire.at(-1).body.save.profiles.main.titles[original.id].progress[2].episode,4);
reply({revision:'file:3',delta:true,save:wire.at(-1).body.save});assert.equal(profile.dirty,false);
console.log('Active My List refresh, revision-only checks, no inactive requests, sparse uploads and in-flight edits passed');
