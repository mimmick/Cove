const assert=require('node:assert/strict'),fs=require('fs');
require('../app/src/main/assets/save-format.js');
let menu,opt,tab=0,editor=false,editLook=false,studio=false,banner=-1,dialog=()=>{},toast=()=>{},render=()=>{},myList={profileChanged(){},syncSafe:()=>true,cloudChanged(){}},scheduled,setTimeout=(f,ms)=>{if(ms){scheduled=f;return 1}return f()},clearTimeout=()=>{scheduled=null},setInterval=()=>{},navigator={onLine:true},state,titles=[{id:'tt12345',name:'Local',type:'movie',updated:100}],calls=[];
const window={addEventListener(){},Cove:{profileInput(){},profileReload(){},library:()=>JSON.stringify(titles),profileApply(s,t){state=JSON.parse(s);titles=JSON.parse(t);return true},profileCloud(op,host,data){calls.push(JSON.parse(data));return true}}};
const app=eval(fs.readFileSync(__dirname+'/../app/src/main/assets/profiles.js','utf8')+';CoveProfiles');
function click(name){const item=menu.find(r=>r[0].startsWith(name));assert(item,name+' in '+menu.map(r=>r[0]));menu=null;item[1]()}
function enter(v){app.open();click('Connect Google');click('Enter pairing');app.input(v)}
app.start();enter('123');assert.equal(calls.length,0);
enter('the-lineup.abcd efgh-2345');assert.equal(calls.pop().code,'ABCDEFGH2345');
app.result('claim',{owner:'x'.repeat(43),host:'the-lineup'});app.visibility(true);assert.equal(calls.length,0);
let cloud={schema:1,profiles:{main:{name:[0,'0'.repeat(32),'Home'],titles:{}}}};
CoveSave.record(cloud.profiles.main,[{id:'tt54321',name:'Cloud',type:'movie'}],'a'.repeat(32),200,false);
function compare(){app.open();click('Compare saves');click('Compare');let data=calls.pop();assert.deepEqual(data.save.profiles.main.titles,{});assert.deepEqual(CoveSave.merge(cloud,data.save),cloud);app.result('sync',{save:cloud});assert(menu.note.includes('Drive newer'),menu.note)}
compare();click('Cancel');assert.equal(titles[0].name,'Local');
compare();click('Host');click('Upload and merge');let upload=calls.pop();assert(upload.save.profiles.main.titles.tt12345);app.result('sync',{save:CoveSave.merge(cloud,upload.save)});assert.equal(titles.length,2);
app.open();click('Compare saves');click('Compare');calls.pop();app.result('sync',{save:cloud});click('Join');click('Replace device');assert.deepEqual(titles.map(t=>t.name),['Cloud']);app.visibility(true);assert.equal(calls.length,0);console.log('PASS');
app.open();click('Compare saves');click('Compare');calls.pop();app.result('sync',{error:'Offline'});assert.equal(titles[0].name,'Cloud');
app.open();click('Enable automatic');click('Enable two-way');menu=null;app.visibility(false);app.visibility(true);scheduled();assert.equal(calls.length,1);console.log('PASS offline and automatic opt-in');

const initial=calls.pop();app.result('sync',{save:CoveSave.merge(cloud,initial.save),revision:'file:1'});
app.open();click('Upload now');const up=calls.pop();assert(up.protocol===2);app.result('sync',{unchanged:true,revision:'file:1'});
app.open();click('Download now');const down=calls.pop();assert.equal(down.readOnly,true);assert.equal(down.revision,undefined);assert.deepEqual(down.save.profiles.main.titles,{});
app.result('sync',{save:cloud,revision:'file:2'});assert(titles.some(t=>t.id==='tt54321'));
app.visibility(false);app.focus(false);
const changed=[...titles,{id:'tt12345',name:'Series',type:'series',season:1,episode:2}];
app.touch(changed,true);const live=calls.pop();assert(live.save.profiles.main.titles.tt12345);assert.equal(live.save.profiles.main.titles.tt12345.progress[2].episode,2);
app.result('sync',{save:CoveSave.merge(cloud,live.save),revision:'file:3'});
assert.equal(state.dirty,false);assert.equal(calls.length,0);assert.equal(scheduled,null);
console.log('PASS explicit upload/download, immediate hidden episode sync, no idle background requests');
