// Runs the launcher's banner code without a WebView: timeframes, cross-checks and backups.
process.env.TZ='America/Los_Angeles';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const assets='app/src/main/assets/',day=86400000,now=Date.parse('2026-12-23T20:00:00Z');
function launcher(){
 const node={textContent:'',classList:{toggle(){},add(){},remove(){}}},asked=[];
 class Clock extends Date{constructor(...a){a.length?super(...a):super(now)} static now(){return now}}
 const c={console,Date:Clock,native:true,navigator:{onLine:true},document:{addEventListener(){},body:node,hidden:false,querySelectorAll:()=>[]},$:()=>node,el:()=>node,
  setTimeout:()=>0,clearTimeout(){},setInterval(){},clearInterval(){},tab:0,menu:null,move:null,editor:null,window:{},asked,titles:[],
  lastInput:-Infinity,performance:{now:()=>0},myList:{bannerTitles:()=>c.titles,libraryRevision:()=>c.titles.length},Cove:{board:()=>'{}',saveBoard(){},scores:k=>asked.push(k),bannerScores:k=>asked.push(k)}};
 vm.createContext(c);
 for(const f of ['clubs.js','verify.js','cinema.js','sports.js','board.js'])vm.runInContext(fs.readFileSync(assets+f,'utf8').replace(/^(const|let) /gm,'var '),c,{filename:f});
 c.board.on=[true,true];c.board.design=[{speed:0},{speed:0,art:1}];c.livePage=true;c.banner=0;
 return c
}
const film=(name,days,from,platform='In theaters',more={})=>({id:name.toLowerCase(),name,t:now+days*day,type:'movies',platform,image:'',video:'',extra:'',score:10,update:0,announced:0,imdb:'',from,...more});

{ // Two publishers agree, contradict each other, or stand alone.
 const c=launcher(),rows=c.crossCheck([
  film('Agreed',10,'rt','In theaters',{image:'poster'}),film('Agreed',11,'mc','In theaters',{video:'v'}),
  film('Moved',10,'rt'),film('Moved',24,'mc'),film('Alone',5,'rt'),film('Twice listed',5,'rt'),film('Twice listed',5,'rt'),
  film('Cinema then home',-20,'rt'),film('Cinema then home',6,'mc','Rent or buy')
 ],now),get=n=>rows.filter(r=>r.name===n);
 assert.equal(get('Agreed').length,1);assert.equal(get('Agreed')[0].sources,2);
 assert.equal(get('Agreed')[0].image+get('Agreed')[0].video,'posterv');assert.equal(c.checkedLabel(get('Agreed')[0]),'✓ Confirmed');
 assert.equal(get('Moved').length,1);assert.equal(get('Moved')[0].from,'rt');assert.equal(c.checkedLabel(get('Moved')[0]),'Date unconfirmed');
 assert.equal(c.checkedLabel(get('Alone')[0]),'');assert.equal(get('Twice listed')[0].sources,1);
 assert.equal(get('Cinema then home').map(r=>r.type+r.disputed).join(),'recentfalse,moviesfalse')
}
{ // Every timeframe setting decides what is shown.
 const c=launcher();
 c.board.cache['film:soon']={at:now,rows:[film('Near',20,'rt'),film('Far',100,'rt'),film('Old',-25,'rt')]};
 const names=()=>Array.from(c.entertainment(now),x=>x.name).sort().join();
 assert.equal(names(),'Near');
 c.board.spans.movies=120;assert.equal(names(),'Far,Near');
 c.board.spans.movies=7;c.board.spans.recent=30;assert.equal(names(),'Old');
 c.board.spans.movies=999;assert.equal(c.span('movies'),70);
 c.stepSpan('episodes');assert.equal(c.span('episodes'),14);c.stepSpan('episodes');assert.equal(c.span('episodes'),1)
}
{ // Daily shows stay out unless the person follows them.
 const c=launcher(),ep=(name,type,season)=>({number:5,season,type:'regular',airdate:'2026-12-23',show:{name,type,language:'English',weight:90,network:{name:'ABC',country:{code:'US'}}}});
 c.board.cache['film:tv-2026-12-23']={at:now,...c.filmParse('film:tv-2026-12-23',JSON.stringify([ep('Morning News','News',2026),ep('Drama','Scripted',2),ep('Soap','Scripted',2026)]),now)};
 const names=()=>Array.from(c.entertainment(now),x=>x.name).join();
 assert.equal(names(),'Drama');c.board.series=['Soap'];assert.equal(names(),'Soap')
}
const game=(t,state,score,extra={})=>JSON.stringify({id:'7',date:new Date(t).toISOString(),name:'A at B',...extra,competitions:[{status:{type:{state,completed:state==='post',description:'Final'}},competitors:[
 {homeAway:'home',score:score?.[1],team:{displayName:'Boston Celtics',abbreviation:'BOS'}},{homeAway:'away',score:score?.[0],team:{displayName:'Miami Heat',abbreviation:'MIA'}}]}]});
function match(t,over={}){return JSON.stringify({event:[{strEvent:'Boston Celtics vs Miami Heat',strTimestamp:new Date(t).toISOString().slice(0,19),strStatus:'NS',strPostponed:'no',strSport:'Basketball',strLeague:'NBA',...over}]})}
function sport(t,state,score,extra){
 const c=launcher(),key='basketball/nba:2';c.board.follows=[{name:'Celtics',league:'basketball/nba',team:'2',key}];
 c.board.cache[key]={...c.parseFeed(key,'{"events":['+game(t,state,score,extra)+']}'),at:now};c.board.on=[true,false];
 return c
}
{ // The next game is checked once against the second source.
 const t=now+5*3600000,c=sport(t,'pre'),key='verify:2026-12-24/Boston_Celtics_vs_Miami_Heat',info=()=>c.cards(0,now)[0].info;
 assert(!info().includes('onfirmed'));assert.deepEqual(c.asked,[key]);
 const put=(when,over)=>{c.board.cache[key]={...c.parseFeed(key,match(when,over)),at:now}};
 put(t);assert(info().includes('✓ Confirmed'));put(t+3600000);assert(info().includes('Time unconfirmed'));
 put(t,{strPostponed:'yes'});assert(info().includes('postponed'));put(t,{strLeague:'WNBA'});assert(!info().includes('onfirmed'));
 put(t,{strEvent:'Boston Celtics vs Orlando Magic'});assert(!info().includes('onfirmed'));
 assert.equal(c.asked.length,1);
 const later=sport(now+6*day,'pre');later.cards(0,now);assert.equal(later.asked.length,0)
}
{ // A live game asks for one game, and the second source steps in when ESPN fails.
 const t=now-2.5*3600000,c=sport(t,'pre');c.cards(0,now);assert.deepEqual(c.asked,['basketball/nba:game7']);
 c.requests.clear();c.board.cache['basketball/nba:2'].at=now-3600000;c.failures['basketball/nba:game7']=now+60000;
 const key='verify:2026-12-23/Boston_Celtics_vs_Miami_Heat';
 c.board.cache[key]={...c.parseFeed(key,match(t,{strStatus:'FT',intHomeScore:'101',intAwayScore:'99'})),at:now};
 const card=c.cards(0,now)[0];assert(card.name.includes('MIA 99')&&card.name.includes('BOS 101'),card.name);assert(card.info.startsWith('Final'))
}
{ // Final scores leave when their timeframe ends.
 const c=sport(now-20*3600000,'post',['99','101']),shown=()=>c.cards(0,now)[0].name.includes('101');
 assert(!shown());c.board.spans.finals=24;assert(shown());c.board.spans.finals=12;assert(!shown());
 const recent=sport(now-3*3600000,'post',['99','101']);assert(recent.cards(0,now)[0].name.includes('101'));
 recent.board.spans.finals=0;assert(!recent.cards(0,now)[0].name.includes('101'))
}
{ // A start time that is still open keeps its Eastern date on a Pacific TV.
 const c=launcher(),e=c.parseFeed('football/nfl:1','{"events":['+game(Date.parse('2027-01-10T05:00:00Z'),'pre',null,{timeValid:false})+']}').events[0];
 assert.equal(new Date(e.t).getDate(),10);assert(e.tba)
}
{ // Browsing a banner steps through kept cards. New data, settings or saved titles rebuild them.
 const c=launcher();let ranked=0;const check=c.crossCheck;c.crossCheck=(...a)=>{ranked++;return check(...a)};
 c.board.cache['film:soon']={at:now,rows:[film('One',3,'rt'),film('Two',4,'rt')]};
 const first=c.entertainment(now);assert.equal(c.entertainment(now),first);assert.equal(ranked,1);
 c.board.cache['film:theaters']={at:now,rows:[film('Three',5,'rt')]};
 c.livePage=false;c.requests.clear();c.requests.set('film:home',{});assert.equal(c.entertainment(now),first,'wait for the last feed');
 c.requests.clear();assert.equal(c.entertainment(now).length,3);assert.equal(ranked,2);
 c.board.movies.movies=false;c.requests.set('film:home',{});assert.equal(c.entertainment(now)[0].name,'Loading releases…');
 c.board.movies.movies=true;c.titles=[{id:'tt1',type:'movie',name:'Saved',date:'2026-12-30'}];
 assert(c.entertainment(now).some(x=>x.name==='Saved'))
}
{ // Arrows switch banners until OK selects one. Then they scroll it.
 const c=launcher();c.lists=[[{},{},{}],[{},{},{video:'v'}]];c.counts=[3,3];c.drawRibbons=()=>{c.activeFilm=c.lists[1][c.slide[1]]};c.render=()=>{};
 const played=[];c.Cove.trailer=v=>played.push(v);
 const press=(...keys)=>{keys.forEach(c.bannerKey);return [c.banner,c.bannerBrowsing,...c.slide].join()};
 c.focusBanner(1);assert.equal(press(22),'1,false,0,0');assert.equal(press(21),'0,false,0,0');assert.equal(press(22,23),'1,true,0,0');
 assert.equal(press(22,22),'1,true,0,2');press(23);assert.equal(played.join(),'v');
 assert.equal(press(4),'1,false,0,2');press(23,4,23);assert.equal(played.length,1);
 assert.equal(press(20),'-1,false,0,2');
 c.focusBanner(0);assert.equal(press(23,21),'0,true,2,2');assert.equal(press(23),'0,false,2,2')
}
{ // Dates read the same as before.
 const c=launcher();
 for(let i=0;i<400;i+=7){const t=now+i*day*.9;
  assert.equal(c.when(t,false),new Date(t).toLocaleString('en-US',{weekday:'short',month:'short',day:'numeric',hour:'numeric',minute:'2-digit'}));
  assert.equal(c.when(t,true),new Date(t).toLocaleString('en-US',{weekday:'short',month:'short',day:'numeric'})+' · Time TBA')}
}
{ // The page's scripts share one scope, so two of them must never declare the same name.
 const seen=new Map(),page=fs.readFileSync(assets+'index.html','utf8');
 const sources=[...page.matchAll(/<script(?: src="([^"]+)")?>([\s\S]*?)<\/script>/g)].map(([,src,code])=>[src||'index.html',src?fs.readFileSync(assets+src,'utf8'):code]);
 for(const [file,code] of sources)for(const [,name] of code.matchAll(/^(?:const|let|function|class) +([\w$]+)/gm)){
  assert(!seen.has(name),name+' is declared in '+seen.get(name)+' and '+file);seen.set(name,file)
 }
 assert(seen.size>200)
}
console.log('PASS banner timeframes, cross-checks and backups');
