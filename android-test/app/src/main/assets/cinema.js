// Calendar boundaries use local dates, including across daylight-saving changes.
function calendarDay(t){
 const d=new Date(t);return Date.UTC(d.getFullYear(),d.getMonth(),d.getDate())/86400000
}
let dayAsked,dayFound;
function daysOut(t,now){
 // Whole lists compare against one moment.
 if(now!==dayAsked){dayAsked=now;dayFound=calendarDay(now)}
 return calendarDay(t)-dayFound
}
function localISO(now,n){
 const d=new Date(now);d.setDate(d.getDate()+n);
 return [d.getFullYear(),String(d.getMonth()+1).padStart(2,'0'),String(d.getDate()).padStart(2,'0')].join('-')
}
const categories={movies:'Upcoming movies',premieres:'TV & season premieres',episodes:'New episodes',trailers:'Trailers & teasers',recent:'Recently released'};
// How far ahead or back each kind of card may be. Final scores count hours since the start.
const spans={
 sports:{name:'Upcoming games & events',std:45,steps:[1,3,7,14,30,45,60,90,180],sport:true},
 finals:{name:'Final scores',std:4,steps:[0,4,12,24,48,72],hours:true,sport:true},
 movies:{name:'Upcoming movies',std:70,steps:[7,14,30,45,70,120,180]},
 premieres:{name:'TV & season premieres',std:70,steps:[7,14,30,45,70,120,180]},
 episodes:{name:'New episodes',std:8,steps:[1,3,5,8,14]},
 trailers:{name:'Trailers & teasers',std:10,steps:[3,7,10,14,30,60],back:true},
 recent:{name:'Recently released',std:10,steps:[3,7,10,14,30,60],back:true},
 myList:{name:'My List releases',std:70,steps:[7,14,30,45,70,120,180]}
};
function span(key){
 const f=spans[key],v=board.spans?.[key];
 return f.steps.includes(v)?v:f.std
}
function stepSpan(key){
 const {steps}=spans[key];board.spans[key]=steps[(steps.indexOf(span(key))+1)%steps.length]
}
function spanText(key){const n=span(key);return n+(spans[key].hours?' hour':' day')+(n===1?'':'s')}
function spanLabel(key){
 return key==='finals'?(span(key)?'Until '+spanText(key)+' after the start':'Hidden'):(spans[key].back?'Last ':'Next ')+spanText(key)
}
const studios={netflix:'Netflix',sony:'Sony Pictures',prime:'Prime Video',universal:'Universal Pictures',paramount:'Paramount Pictures',disney:'Disney',warner:'Warner Bros.',marvel:'Marvel',a24:'A24',hbomax:'HBO Max',appletv:'Apple TV',neon:'NEON',focus:'Focus Features'};
const filmText=s=>String(s||'').replace(/<[^>]*>/g,' ').replace(/&(?:amp|#38);/g,'&').replace(/&(?:#39|#x27|apos|rsquo);/gi,"'").replace(/&quot;/g,'"').replace(/&nbsp;/g,' ').replace(/\s+/g,' ').trim();
const take=(s,re)=>filmText((s.match(re)||[])[1]);
const plainName=s=>s.replace(/\s*(\[[^\]]*\]|\((?:19|20)\d\d\))/g,'').trim();
const idFor=name=>norm(plainName(name).replace(/&/g,' and ')).replace(/\s+season \d+$/,'')||name;
const watchLink=s=>take(s,/(?:youtube\.com\/watch\?v=|youtu\.be\/)([\w-]{11})/);
const bigPlatform=/Netflix|HBO|Apple TV|Hulu|Disney|Paramount|Prime Video/i;
// Metacritic groups table rows under one heading for each day.
function calendarRows(text,now,each){
 for(const block of text.split(/<h3 class="cms-h3">/).slice(1)){
  let day=take(block,/^[^/]*\/([^<]+)/);
  if(!/20\d\d/.test(day)){
   const year=new Date(now).getFullYear();day+=', '+(year+(daysOut(Date.parse(day+', '+year),now)<-180?1:0))
  }
  const t=Date.parse(day+' 12:00');if(!t||daysOut(t,now)>181)continue;
  for(const line of block.split('</table>')[0].split('<tr>').slice(1)){
   const cells=line.split(/<td[^>]*>/),s=cells[2]||'';
   const name=filmText(s.split(/<br|<img|<a href="https:\/\/(?:www\.)?(?:youtube\.com|youtu\.be)/)[0]).replace(/^\(\$\)\s*/,'').replace(/\s*[-–|]$/,'').trim();
   each(t,name,s,cells[3]||'')
  }
 }
}
function filmParse(key,text,now=Date.now()){
 const src=key.slice(5),from=publisherOf(src),rows=[],old=board.cache[key];
 const same=r=>r.id+'|'+r.platform+'|'+r.extra,prior=new Map((old?.rows||[]).map(r=>[same(r),r]));
 function add(name,t,type,platform,{image='',video='',extra='',score=0,imdb='',daily=false}={}){
  if(!name||!Number.isFinite(t)||daysOut(t,now)<-61)return;
  const r={id:idFor(name),name:plainName(name),t,type,platform,image,video,extra,score,imdb,from};
  if(daily)r.daily=true;
  const before=prior.get(same(r)),changed=before&&type!=='trailers'&&type!=='episodes'&&calendarDay(before.t)!==calendarDay(t);
  r.update=changed?now:before?.update||0;
  // Only the full calendars can show that a title is new. Titles at the far edge merely came into range.
  r.announced=before?.announced||(!before&&old&&from==='mc'&&daysOut(t,now)<175?now:0);
  rows.push(r)
 }
 if(src==='soon'||src==='theaters'||src==='home'){
  // These lists are sorted by popularity.
  text.split('data-media-url="').slice(1,41).forEach((part,n)=>{
   const s=part.split('</media-info-tile>')[0],label=take(s,/item-start-date"[^>]*>([^<]+)/),again=/^re-/i.test(label);
   const t=Date.parse(label.replace(/^[a-z-]+ /i,'')+' 12:00');
   add(take(s,/item-title"[^>]*>([^<]+)/),t,t<now?'recent':'movies',src==='home'?'At home':'In theaters',
    {image:take(s,/src="(https:\/\/resizing\.flixster\.com\/[^"]+)"/),extra:again?'Re-release':'',score:Math.max(0,30-n)-(again?30:0)})
  });
  if(!rows.length)throw Error()
 }else if(src==='calendar'){
  calendarRows(text,now,(t,name,s,cell)=>{
   const how=filmText(cell),again=/rerelease/i.test(how);
   // A wider rollout is not a second release.
   if(!how||/expand/i.test(how))return;
   const stream=take(how,/^Streaming \(([^)]+)\)/),wide=/WIDE/.test(how);
   add(name,t,t<now?'recent':'movies',stream||(/^RENT/i.test(how)?'Rent or buy':wide?'In theaters':'Select theaters'),
    {video:watchLink(s),extra:again?'Re-release':'',score:(wide?18:0)+(bigPlatform.test(stream)?12:0)+(watchLink(s)?6:0)-(again?30:0)})
  });
  if(!rows.length)throw Error()
 }else if(src==='tvcal'){
  calendarRows(text,now,(t,name,s,cell)=>{
   const platform=filmText(cell).replace(/\s+\d{1,2}(:\d+)?[ap].*$/,'');
   if(!platform||/live event|sports|special presentation/i.test(s))return;
   // The film calendar already lists these.
   if(/tvcalmovie|\/movie\//.test(s))return;
   const season=take(s,/\/season-(\d+)\//),video=watchLink(s),genre=filmText(s.split('<br>')[1]);
   add(name,t,'premieres',platform,{video,extra:/special/i.test(genre.split(':')[0])?'Special':/tvcalnewseries/.test(s)?'Series premiere':season?'Season '+season:'New season',
    score:(video?16:0)+(bigPlatform.test(platform)?12:0)})
  });
  if(!rows.length)throw Error()
 }else if(studios[src]){
  if(!text.includes('<feed '))throw Error();
  for(const s of text.split('<entry>').slice(1)){
   const title=take(s,/<title>([^<]+)/),video=take(s,/<yt:videoId>([\w-]{11})</),year=Number(take(title,/\((20\d\d|19\d\d)\)/));
   if(!video||!/(trailer|teaser)/i.test(title)||/reaction|breakdown|behind the|fan edit|fortnite|creator collection/i.test(title))continue;
   // Studios also upload trailers of older films.
   if(year&&year<new Date(now).getFullYear())continue;
   const name=title.replace(/\s*(?:[|–—]|\s-|:)\s*(?:(?:official|final|new|full|main|international|movie|theatrical|teaser)\s+)*(?:trailer|teaser).*$/i,'').replace(/\s+(?:official )?(trailer|teaser).*$/i,'');
   add(name,Date.parse(take(s,/<published>([^<]+)/)),'trailers',studios[src],{video,extra:/teaser/i.test(title)?'Teaser':'Trailer',score:20})
  }
 }else{
  for(const ep of JSON.parse(text)){
   const show=ep._embedded?.show||ep.show,platform=show?.webChannel||show?.network;
   if(!show||!ep.number||!ep.season||!platform||ep.type!=='regular'||(show.language!=='English'&&!/Netflix|Prime Video|Disney|Apple TV|Hulu|Max|Crunchyroll/i.test(platform.name)))continue;
   if(platform.country&&platform.country.code!=='US')continue;
   const first=ep.number===1,daily=/^(News|Talk Show|Sports)$/.test(show.type)||ep.season>1900;
   add(show.name,Date.parse(ep.airdate+'T12:00:00'),first&&!daily?'premieres':'episodes',platform.name,
    {image:show.image?.medium,extra:first&&!daily?(ep.season===1?'Series premiere':'Season '+ep.season):'S'+ep.season+' E'+ep.number,
     score:(show.rating?.average||0)+(show.weight||0)/5,imdb:show.externals?.imdb||'',daily})
  }
 }
 // The calendars drop past days, so keep their recent releases as evidence for the look-back timeframe.
 if(from==='mc'){
  const listed=new Set(rows.map(same));
  for(const r of old?.rows||[])if(daysOut(r.t,now)<0&&daysOut(r.t,now)>=-61&&!listed.has(same(r)))rows.push(r)
 }
 return {rows:rows.slice(0,450)}
}
let pendingArt='',posterTimer=0,posterTicket=0,activeFilm=null;
const artCache=new Map(),badPosters=new Map();
function posterReady(ticket,data){
 if(ticket<0){logoReady(ticket,data);return}
 if(ticket!==posterTicket||!activeFilm)return;
 const src=pendingArt;pendingArt='';if(src!==activeFilm.image)return;
 if(!data){$('#ribbons .poster')?.remove();badPosters.set(src,Date.now()+3600000);return}
 if(artCache.size>=12)artCache.delete(artCache.keys().next().value);
 artCache.set(src,'data:image/jpeg;base64,'+data);showPoster()
}
function showPoster(){
 const img=$('#ribbons .poster'),src=activeFilm?.image;
 if(!img||!src)return;
 if(badPosters.get(src)>Date.now()){img.remove();return}
 if(artCache.has(src)){
  img.onerror=()=>{artCache.delete(src);badPosters.set(src,Date.now()+3600000);img.remove()};
  img.onload=()=>{
   const ratio=img.naturalWidth/img.naturalHeight;
   if(ratio<.48||ratio>.85){img.onerror();return}
   img.classList.add('ready')
  };
  img.src=artCache.get(src)
 }else if(native&&Cove.poster&&livePage&&pendingArt!==src){
  pendingArt=src;
  const token=++posterTicket;
  // Skip the posters of cards that are only passed by.
  clearTimeout(posterTimer);
  posterTimer=setTimeout(()=>{
   if(token!==posterTicket)return;
   if(activeFilm?.image!==src){pendingArt='';return}
   if(src.startsWith('list:'))myList.bannerPoster(src.slice(5),data=>posterReady(token,data));
   else Cove.poster(src,token)
  },quietIn(140))
 }
}
// Accept poster feeds only, including when an older cache contains trailer thumbnails.
function posterSource(src){
 return /^https:\/\/(resizing\.flixster\.com|static\.tvmaze\.com)\//.test(src)?src:''
}
function personalCards(titles,now,enabled){
 const byName=new Map(),byId=new Map(),cards=[];
 for(const t of titles){
  const series=t.type==='series',key=idFor(t.originalName||t.name);
  const release=Date.parse(t.date+'T12:00:00'),d=daysOut(release,now);
  if(d>span('myList'))continue;
  const details=series?['S'+(t.season||1)+' E'+(t.episode||1),t.seasons?.[t.season]?t.seasons[t.season]+' episodes':'',t.status]:
   [t.year,t.runtime,t.group||'Movie'];
  const info=details.filter(Boolean).join(' · ');
  const entry={id:'list:'+t.id,image:'list:'+t.id,name:t.name,tag:'My List',info,activity:t.activity||0};
  byId.set(t.id,entry);
  const match=(series?'series:':'movie:')+key;
  byName.set(match,byName.has(match)?null:entry);
  if(d>=0){
   if(!enabled(series?'premieres':'movies'))continue;
   entry.tag+=' · '+(d===0?'Today':d===1?'Tomorrow':'In '+d+' days');
   entry.info=[dateText(release,{month:'short',day:'numeric'}),series?'Series premiere':'Movie',t.runtime].filter(Boolean).join(' · ');
   entry.activity=now+(181-d)*86400000
  }
  cards.push(entry)
 }
 cards.sort((a,b)=>b.activity-a.activity);
 return {cards,match:r=>{
  if(r.imdb)return byId.get(r.imdb);
  const tv=byName.get('series:'+r.id),movie=byName.get('movie:'+r.id);
  if(r.type==='trailers')return tv&&movie?null:tv||movie;
  return r.type==='episodes'||r.type==='premieres'?tv:movie
 }}
}
const isDay=key=>/^film:(us-|tv-)?\d{4}-\d\d-\d\d$/.test(key);
// Refresh what can still change soon, and leave the rest alone to save data.
function feedHours(src,now){
 if(isDay('film:'+src))return daysOut(Date.parse(src.slice(-10)+'T12:00:00'),now)<=1?24:96;
 return {calendar:72,tvcal:48}[src]||24
}
// The last result, kept while its feeds, settings, saved titles and time window are the same.
let filmKey='',filmFeeds=[],filmCards=null,checkedFeeds=[],checkedDay,checkedRows;
const sameFeeds=(a,b)=>a.length===b.length&&a.every((x,i)=>x===b[i]);
function entertainment(now){
 const enabled=k=>board.movies[k]!==false;
 const feeds=[];
 if(enabled('movies'))feeds.push('soon');
 if(enabled('movies')||enabled('recent'))feeds.push('theaters','calendar');
 if(enabled('recent'))feeds.push('home');
 if(enabled('premieres'))feeds.push('tvcal');
 if(enabled('trailers'))feeds.push(...Object.keys(studios));
 if(enabled('episodes'))for(let i=0;i<=span('episodes');i++)feeds.push(...['','us-','tv-'].map(list=>list+localISO(now,i)));
 const fresh=[];
 for(const key of Object.keys(board.cache))if(isDay(key)&&daysOut(Date.parse(key.slice(-10)+'T12:00:00'),now)<-2)delete board.cache[key];
 for(const src of feeds){
  const key='film:'+src;
  const data=getFeed(key,feedHours(src,now)*hour);
  if(data&&now-data.at<7*24*hour)fresh.push(data.rows)
 }
 const key=JSON.stringify([board.movies,board.spans,board.series,myList.libraryRevision(),Math.floor(now/600000),localISO(now,0)]);
 if(filmCards&&filmKey===key){
  if(sameFeeds(filmFeeds,fresh))return filmCards;
  // Feeds load one after another. Rank them once, after the last one.
  if(filmCards.length>1&&Array.from(requests.keys()).some(k=>k.startsWith('film:')))return filmCards
 }
 const today=calendarDay(now);
 if(checkedDay!==today||!sameFeeds(checkedFeeds,fresh)){checkedRows=crossCheck(fresh.flat(),now);checkedFeeds=fresh;checkedDay=today}
 const rows=checkedRows,personal=personalCards(enabled('myList')?myList.bannerTitles():[],now,enabled);
 const wanted=(board.series||[]).map(idFor),followed=id=>wanted.some(q=>id.includes(q));
 const unique=new Map(),videos=new Map();
 for(const r of rows){
  if(!enabled(r.type))continue;
  if(r.daily&&!personal.match(r)&&!followed(r.id))continue;
  if(r.type==='episodes'&&!personal.match(r)&&wanted.length&&!followed(r.id))continue;
  if(r.type==='trailers'){if(!videos.has(r.id)||videos.get(r.id).t<r.t)videos.set(r.id,r);continue}
  const d=daysOut(r.t,now);
  if(d>span(r.type)||d<-(r.type==='episodes'?0:span('recent'))||d<0&&!enabled('recent'))continue;
  const score=r.score+(followed(r.id)?200:0)+(r.update>now-7*24*hour?100:0)+(d===0?26:Math.max(0,15-Math.abs(d)))+(r.type==='premieres'?8:0);
  const prev=unique.get(r.id);
  if(prev?.type==='premieres'&&r.type==='episodes'&&daysOut(prev.t,now)>=0)continue;
  if(prev?.type==='episodes'&&r.type==='episodes'&&prev.t<=r.t)continue;
  if(!prev||prev.type==='episodes'&&r.type==='episodes'||prev.score<score||r.type==='premieres'&&prev.type==='episodes'&&d>=0)
   unique.set(r.id,{...r,score,image:posterSource(r.image)||posterSource(prev?.image),video:r.video||prev?.video})
 }
 for(const [id,v] of videos){
  if(daysOut(v.t,now)<-span('trailers')||v.t>now)continue;
  const item=unique.get(id);
  if(item){item.video=v.video;item.image=item.image||v.image;item.extra='New '+v.extra;item.score+=24}
  else if(!rows.some(r=>r.id===id&&r.type!=='trailers'&&daysOut(r.t,now)>Math.max(70,span('movies'))))unique.set(id,v)
 }
 const featured=[],used=new Set(),posters=new Map();
 for(const r of rows)if(posterSource(r.image))posters.set((['episodes','premieres'].includes(r.type)?'tv:':'film:')+r.id,r.image);
 const groups=Object.keys(categories).map(type=>[...unique.values()].filter(x=>x.type===type).sort((a,b)=>b.score-a.score||Math.abs(a.t-now)-Math.abs(b.t-now)));
 const list=[];
 // Show saved shows first, including the start of their eight-day window.
 if(board.series.length)groups[2].sort((a,b)=>a.t-b.t);

 for(let index=0;groups.some(g=>g.length>index);index++)for(const g of groups){
  const r=g[index];if(!r)continue;
  const entry=personal.match(r);
  if(!entry&&list.length>=32)continue;
  const d=daysOut(r.t,now),trailer=r.type==='trailers',date=dateText(r.t,{month:'short',day:'numeric'});
  const tag=trailer?'New '+r.extra:r.update>now-7*24*hour?'Date changed':d===0?'Today':d<0?'Just released':r.announced>now-3*24*hour?'Announced':d===1?'Tomorrow':'In '+d+' days';
  const image=entry?.image||posterSource(r.image)||posters.get((['episodes','premieres'].includes(r.type)?'tv:':'film:')+r.id);
  const card={id:r.id,name:entry?.name||r.name,tag,image,video:r.video,info:[!trailer&&r.extra,date,r.platform,!trailer&&checkedLabel(r)].filter(Boolean).join(' · ')};
  if(entry){
   used.add(entry.id);card.tag='My List · '+tag;
   featured.push({...card,days:Math.abs(d)})
  }else list.push(card)
 }
 featured.sort((a,b)=>a.days-b.days);
 const picks=featured.concat(personal.cards.filter(x=>!used.has(x.id)));
 // Alternate personal and discovery cards without duplicating matched shows.
 const mixed=[];
 for(let i=0;mixed.length<32&&(i<picks.length||i<list.length);i++){
  if(picks[i])mixed.push(picks[i]);
  if(list[i]&&mixed.length<32)mixed.push(list[i])
 }
 if(mixed.length){filmKey=key;filmFeeds=fresh;filmCards=mixed;return mixed}
 filmCards=null;
 return [{tag:'Movies & TV',name:!feeds.length?'Choose categories':feeds.some(k=>requests.has('film:'+k))?'Loading releases…':'No listings available',info:'Choose categories to personalize this banner'}]
}
