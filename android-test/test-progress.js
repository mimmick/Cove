const assert=require('node:assert/strict');
const code=require('node:fs').readFileSync('app/src/main/assets/library.js','utf8');
const read=code.slice(code.indexOf(' function readVisit(live=false){'),code.indexOf('  if(v.steps>0&&'));
assert(read.includes('t.season=s'));
for(const [original,desired,expected] of [
 [2,3,3],[2,7,2],[4,3,4]
]){
 let saved=[{id:'tt1234567',episode:original,season:1,type:'series',seasons:{1:12,2:6}}];
 let visit={id:saved[0].id,episode:2,season:1,manualS:2,manualE:desired,steps:0,elapsed:1};
 const api={returnVisit:()=>JSON.stringify(visit)},watchSettings={estimate:false},online=true,tab=0;
 const loadSaved=()=>{},find=()=>saved[0],store=()=>{},render=()=>{},toast=()=>{},place=t=>{t.placed=t.url};
 eval(read+'}\nreadVisit()');
 assert.equal(saved[0].episode,expected);
 assert.equal(saved[0].season,expected===3?2:1);
}
{
 let saved=[{id:'tt1234567',episode:2,season:1,type:'series',seasons:{1:12,2:6}}],urgent=false;
 let visit={id:saved[0].id,episode:2,season:1,manualS:2,manualE:3,steps:0,elapsed:1,going:true};
 const api={liveReturnVisit:()=>JSON.stringify(visit)},watchSettings={estimate:false},online=false,tab=0;
 const loadSaved=()=>{},find=()=>saved[0],store=u=>{urgent=u},render=()=>{throw Error('hidden redraw')},toast=()=>{},place=()=>{};
 eval(read+'}\nreadVisit(true)');
 assert.equal(saved[0].episode,3);assert.equal(urgent,true);
}
console.log('PASS explicit progress, stale visit, season bounds and hidden live update');
