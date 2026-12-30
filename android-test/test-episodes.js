// The launcher side of episode detection: what the player receives, and what its answers do to My List.
const assert=require('node:assert/strict');
const code=require('node:fs').readFileSync('app/src/main/assets/library.js','utf8');
const cut=(from,to)=>{const i=code.indexOf(from),j=code.indexOf(to,i);assert(i>=0&&j>i,from);return code.slice(i,j)};
const source=cut(' // The episode was chosen while',' function launch(t){')+cut(' // The player was told that',' function readVisit(live=false){');
function setup(saved){
 const log={searched:'',toast:'',stored:0,focused:null};
 const make=new Function('saved','log',`
  let unknown=null,banner=0,tab=7,side=true,filter='',dialog='x',type='movie',fromWatch=false,detectTimer=0;
  const loadSaved=()=>{},find=id=>saved.find(t=>t.id===id),store=()=>log.stored++,render=()=>{},toast=s=>log.toast=s;
  const focusTitle=t=>log.focused=t,search=q=>{log.searched=q;log.unknown=unknown;log.state={tab,side,type,fromWatch,dialog}},recency=t=>t.updated||0;
  ${source}
  return {place,placed,playerClues,answered}`);
 return {...make(saved,log),log}
}
const show=(id,name,x={})=>({id,name,type:'series',season:1,episode:1,seasons:{1:3,2:2},url:'https://a.example/',...x});

// Names keep their positions, unknown ones stay empty, and control characters cannot break a record.
let a=show('tt1','Main',{season:2,originalName:'Haupt',episodeNames:{'1x1':'One','1x3':'Th\x1free\n','2x2':'Last'}});
let b=show('tt2','Other\tshow',{updated:9,season:3,episode:4}),m={id:'tt3',name:'Film',type:'movie',updated:5};
let t=setup([a,b,m]),c=JSON.parse(t.playerClues(a));
assert.equal(c.names,'2\x1f\x1fLast\x1e1\x1fOne\x1f\x1fTh ree \x1e');
assert.equal(c.shelf,'tt2\tOther show\t3\t4\t1:3,2:2\ntt3\tFilm\t0\t0\t');
assert.equal(c.original,'Haupt');
// No details yet.
c=JSON.parse(setup([]).playerClues(show('tt9','New',{seasons:{}})));assert.equal(c.names,'');assert.equal(c.shelf,'');
// Very long shows and lists stay small, and the current season is always included.
const huge=show('tt4','Huge',{season:50,seasons:{},episodeNames:{}});
for(let s=1;s<=99;s++){huge.seasons[s]=60;for(let n=1;n<=60;n++)huge.episodeNames[s+'x'+n]='A fairly long episode title '+s+' '+n}
const many=Array.from({length:2000},(_,i)=>show('tt'+(1000+i),'Title '+i));
c=JSON.parse(setup([huge,...many]).playerClues(huge));
assert(c.names.length<80000&&c.names.startsWith('50\x1f'));assert(c.shelf.length<=40400&&c.shelf.split('\n').length<=300);

// An episode counts as chosen only for the source it was chosen with.
t=setup([a]);
assert.equal(t.placed(show('x','x')),false);assert.equal(t.placed(show('x','x',{episode:4})),true);
let p=show('x','x');t.place(p);assert.equal(t.placed(p),true);p.url='https://b.example/';assert.equal(t.placed(p),false);
assert(cut(' function clearMatches(','function selectService').includes("t.placed=''"));

// Another My List title: it moves, the one that opened the player does not.
a=show('tt1','Main');b=show('tt2','Other');t=setup([a,b]);
t.answered({kind:'have',id:'tt2',s:2,n:2});assert.deepEqual([b.season,b.episode,a.season,a.episode,t.log.stored],[2,2,1,1,1]);assert.equal(t.log.focused,b);
t.answered({kind:'have',id:'tt2',s:2,n:9});t.answered({kind:'have',id:'gone',s:1,n:1});t.answered({kind:'have',id:'tt2',s:0,n:0});
assert.deepEqual([b.season,b.episode,t.log.stored],[2,2,1],'impossible answers change nothing');
m={id:'tt3',name:'Film',type:'movie'};t=setup([a,m]);t.answered({kind:'have',id:'tt3',s:0,n:0});assert(m.activity>0&&!('season' in m));
// A new show: search opens with the name, and the chosen episode waits for the result.
t=setup([a]);t.answered({kind:'new',name:'  Dark Matter ',s:2,n:3});
assert.equal(t.log.searched,'Dark Matter');assert.deepEqual([t.log.unknown.season,t.log.unknown.episode],[2,3]);
assert.deepEqual(t.log.state,{tab:7,side:false,type:'series',fromWatch:true,dialog:''});
for(const bad of [{},{kind:'new'},{kind:'new',name:' '},{kind:'other',name:'x'}]){t=setup([a]);t.answered(bad);assert.equal(t.log.searched,'')}
console.log('PASS episode names for the player, chosen sources, and answers for new, saved and unknown titles');
