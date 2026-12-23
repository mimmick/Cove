// Compares release dates from independent publishers before a title reaches the banner.
// Two lists from one publisher count once, so agreement always means two separate sources.
const publisher={soon:'rt',theaters:'rt',home:'rt',calendar:'mc',tvcal:'mc'};
const publisherOf=src=>publisher[src]||'tvmaze';
const releaseKind=r=>r.type==='premieres'?'tv':/theaters/i.test(r.platform)?'theater':'home';
// When sources disagree: Rotten Tomatoes follows US ticketing, Metacritic is edited by hand for streaming.
const trusted={theater:'rt',home:'mc',tv:'mc'};
function crossCheck(rows,now){
 const groups=new Map(),out=[];
 for(const r of rows){
  if(r.type==='trailers'||r.type==='episodes'){out.push(r);continue}
  const key=r.id+'|'+releaseKind(r);
  groups.has(key)?groups.get(key).push(r):groups.set(key,[r])
 }
 for(const list of groups.values()){
  const kind=releaseKind(list[0]),clusters=[];
  for(const r of list.sort((a,b)=>a.t-b.t)){
   const last=clusters[clusters.length-1];
   if(last&&daysOut(r.t,last[0].t)<=3)last.push(r);else clusters.push([r])
  }
  const found=clusters.map(c=>({c,from:new Set(c.map(r=>r.from))}));
  // Dates that only one publisher lists, while another gives a nearby date, contradict each other.
  const kept=found.filter(a=>{
   const rivals=found.filter(b=>b!==a&&Math.abs(daysOut(a.c[0].t,b.c[0].t))<=60&&![...a.from].some(x=>b.from.has(x)));
   if(!rivals.length)return true;
   a.disputed=a.from.size<2;
   return rivals.every(b=>a.from.size!==b.from.size?a.from.size>b.from.size:a.from.has(trusted[kind])||!b.from.has(trusted[kind])&&a.c[0].t<=b.c[0].t)
  });
  for(const {c,from,disputed} of kept){
   const lead=c.find(r=>r.from===trusted[kind])||c[0],pick=k=>lead[k]||c.map(r=>r[k]).find(Boolean)||'';
   const row={...lead,image:pick('image'),video:pick('video'),imdb:pick('imdb'),
    extra:c.map(r=>r.extra).find(x=>/^Season/.test(x))||pick('extra'),
    update:Math.max(...c.map(r=>r.update||0)),announced:pick('announced')||0,
    score:Math.max(...c.map(r=>r.score))+(from.size-1)*25-(disputed?10:0),sources:from.size,disputed:!!disputed};
   if(kind!=='tv')row.type=daysOut(row.t,now)<0?'recent':'movies';
   out.push(row)
  }
 }
 return out
}
function checkedLabel(r){return r.disputed?'Date unconfirmed':r.sources>1?'✓ Confirmed':''}

// Game times come from ESPN. TheSportsDB is asked once about the next game, and for the score when ESPN fails.
function matchKey(e){
 if(!e.vs||e.tba)return '';
 const name=e.vs.normalize('NFD').replace(/[\u0300-\u036f]/g,'').replace(/&/g,'and').replace(/\s+/g,'_');
 const key='verify:'+(/^UFC/.test(name)?'any':new Date(e.t).toISOString().slice(0,10))+'/'+name;
 return /^[\w:/.'-]{12,99}$/.test(key)?key:''
}
function parseMatch(text){
 const g=JSON.parse(text).event?.[0];
 if(!g)return {game:null};
 const score=[g.intAwayScore,g.intHomeScore],status=g.strStatus||'';
 return {game:{t:Date.parse(g.strTimestamp+'Z'),name:g.strEvent,league:(g.strSport||'')+' '+(g.strLeague||''),status,
  score:score.every(x=>x!=null&&x!=='')?score:null,off:g.strPostponed==='yes',done:/^(FT|AOT|AET|AP|PEN|Match Finished)$/i.test(status)}}
}
// The search is loose, so accept only the same two teams in the same sport.
function sameMatch(league,e,game){
 if(!game||!Number.isFinite(game.t)||/women|wnba|nwsl/i.test(game.league)!==/women|wnba|\.w\.|nwsl|wwc|wchamp/.test(league))return false;
 if(league==='mma/ufc')return norm(game.name).startsWith(norm(e.vs)+' ');
 const sport={basketball:/basketball/i,football:/american football/i,hockey:/hockey/i,baseball:/baseball/i,soccer:/soccer/i}[league.split('/')[0]];
 const ours=e.vs.replace(/&/g,'and').split(' vs ').map(norm),theirs=String(game.name).split(' vs ').map(norm);
 return !!sport?.test(game.league)&&theirs.length===2&&ours.every((x,i)=>x===theirs[i])
}
function matchLabel(league,e,game){
 if(!sameMatch(league,e,game))return '';
 if(game.off)return 'May be postponed';
 const agree=league==='mma/ufc'?Math.abs(game.t-e.t)<36*hour:Math.abs(game.t-e.t)<=20*60000;
 return agree?'✓ Confirmed':'Time unconfirmed'
}
function backupScore(league,e,game){
 if(!sameMatch(league,e,game)||!game.score||e.pair?.length!==2||Math.abs(game.t-e.t)>12*hour)return null;
 const pair=e.pair.map((x,i)=>({...x,points:' '+game.score[i]}));
 return {...e,pair,name:pair.map(x=>x.abbr+x.points).join('   •   '),done:game.done,running:!game.done,detail:game.done?'Final':'In progress'}
}
