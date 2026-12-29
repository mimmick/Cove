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
 const c=vm.createContext({window:{Cove:native,addEventListener(){}},crypto,navigator:{onLine:true},tab:6,
  menu:null,opt:0,editor:null,editLook:null,studio:null,banner:-1,
  setTimeout:fn=>timer.push(fn),setInterval:fn=>{interval=fn},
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
