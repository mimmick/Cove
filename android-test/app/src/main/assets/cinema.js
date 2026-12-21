// Calendar boundaries use local dates, including across daylight-saving changes.
function calendarDay(t){
 const d=new Date(t);return Date.UTC(d.getFullYear(),d.getMonth(),d.getDate())/86400000
}
function daysOut(t,now){return calendarDay(t)-calendarDay(now)}
function localISO(now,n){
 const d=new Date(now);d.setDate(d.getDate()+n);
 return [d.getFullYear(),String(d.getMonth()+1).padStart(2,'0'),String(d.getDate()).padStart(2,'0')].join('-')
}
const categories={movies:'Upcoming movies',premieres:'TV & season premieres',episodes:'New episodes',trailers:'Trailers & teasers',recent:'Recently released'};
const studios={netflix:'Netflix',sony:'Sony Pictures',prime:'Prime Video',universal:'Universal Pictures'};
const filmText=s=>String(s||'').replace(/<[^>]*>/g,' ').replace(/&(?:amp|#38);/g,'&').replace(/&(?:#39|#x27|apos|rsquo);/gi,"'").replace(/&quot;/g,'"').replace(/&nbsp;/g,' ').replace(/\s+/g,' ').trim();
const take=(s,re)=>filmText((s.match(re)||[])[1]);
const idFor=name=>norm(name).replace(/\s+season \d+$/,'')||name;
function filmParse(key,text,now=Date.now()){
 const src=key.slice(5),rows=[],old=board.cache[key],prior=new Map((old?.rows||[]).map(r=>[r.id,r]));
 function add(name,t,type,platform,image,video,extra='',score=0,imdb=''){
  if(!name||!Number.isFinite(t)||daysOut(t,now)<-14)return;
  const id=idFor(name),before=prior.get(id),changed=before&&type!=='trailers'&&type!=='episodes'&&calendarDay(before.t)!==calendarDay(t);
  const update=changed?now:before?.update||0,announced=before?.announced||(!before&&old?now:0);
  rows.push({id,name,t,type,platform,image,video,extra,score,update,announced,imdb})
 }
 if(src==='movies'||src==='recent'){
  for(const part of text.split('data-media-url="').slice(1,41)){
   const s=part.split('</media-info-tile>')[0],date=take(s,/item-start-date"[^>]*>([^<]+)/).replace(/^(Opens|Streaming|Opened) /,'');
   add(take(s,/item-title"[^>]*>([^<]+)/),Date.parse(date+' 12:00'),src,src==='movies'?'In theaters':'At home',take(s,/src="(https:\/\/resizing\.flixster\.com\/[^"]+)"/),'','',Math.max(0,30-rows.length))
  }
  if(!rows.length)throw Error()
 }else if(src==='premieres'){
  for(const block of text.split(/<h3 class="cms-h3">/).slice(1)){
   let day=take(block,/^[^/]*\/([^<]+)/);
   if(!/20\d\d/.test(day)){
    const year=new Date(now).getFullYear();day+=', '+(year+(daysOut(Date.parse(day+', '+year),now)<-180?1:0))
   }
   const t=Date.parse(day+' 12:00');if(!t||daysOut(t,now)>125)continue;
   for(const line of block.split('</table>')[0].split('<tr>').slice(1)){
    const cells=line.split(/<td[^>]*>/),s=cells[2]||'',platform=filmText((cells[3]||'').split('</td>')[0]).replace(/\s+\d{1,2}(:\d+)?[ap].*$/,'');
    if(!platform||/live event|sports|special presentation/i.test(s))continue;
    const name=filmText(s.split(/<br|<img|<a href="https:\/\/(?:www\.)?(?:youtube\.com|youtu\.be)/)[0]).replace(/^\(\$\)\s*/,'').replace(/\s*[-–|]$/,'').trim();
    const season=take(s,/\/season-(\d+)\//),video=take(s,/youtube\.com\/watch\?v=([\w-]{11})/);
    const movie=/tvcalmovie|\/movie\//.test(s);
    add(name,t,movie?(t<now?'recent':'movies'):src,platform,'',video,movie?'':season?'Season '+season:'TV premiere',(video?16:0)+(/Netflix|HBO|Apple TV|Hulu|Disney|Paramount|Prime Video/i.test(platform)?12:0))
   }
  }
  if(!rows.length)throw Error()
 }else if(studios[src]){
  if(!text.includes('<feed '))throw Error();
  for(const s of text.split('<entry>').slice(1)){
   const title=take(s,/<title>([^<]+)/),video=take(s,/<yt:videoId>([\w-]{11})</);
   if(!video||!/(trailer|teaser)/i.test(title)||/reaction|breakdown|behind the|fan edit/i.test(title))continue;
   const name=title.replace(/\s*(?:[|–—]|\s-|:)\s*(?:(?:official|final|new|full|main|international)\s+)*(?:trailer|teaser).*$/i,'').replace(/\s+(?:official )?(trailer|teaser).*$/i,'');
   add(name,Date.parse(take(s,/<published>([^<]+)/)),'trailers',studios[src],'',video,/teaser/i.test(title)?'Teaser':'Trailer',20)
  }
 }else{
  for(const ep of JSON.parse(text)){
   const show=ep._embedded?.show,platform=show?.webChannel;
   if(!show||!ep.number||!ep.season||!platform||ep.type!=='regular'||(show.language!=='English'&&!/Netflix|Prime Video|Disney|Apple TV|Hulu|Max|Crunchyroll/i.test(platform.name)))continue;
   if(platform.country&&platform.country.code!=='US')continue;
   add(show.name,Date.parse(ep.airdate+'T12:00:00'),ep.number===1?'premieres':'episodes',platform.name,show.image?.medium,'',ep.number===1?'Season '+ep.season:'S'+ep.season+' E'+ep.number,show.rating?.average*3||0,show.externals?.imdb||'')
  }
 }
 return {rows:rows.slice(0,450)}
}
let pendingArt='',posterTicket=0,activeFilm=null;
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
  if(src.startsWith('list:'))myList.bannerPoster(src.slice(5),data=>posterReady(token,data));
  else Cove.poster(src,token)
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
  if(d>70)continue;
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
   entry.info=[new Date(release).toLocaleDateString('en-US',{month:'short',day:'numeric'}),series?'Series premiere':'Movie',t.runtime].filter(Boolean).join(' · ');
   entry.activity=now+(71-d)*86400000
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
function entertainment(now){
 const enabled=k=>board.movies[k]!==false;
 const personal=personalCards(enabled('myList')?myList.bannerTitles():[],now,enabled);
 const feeds=[];
 if(enabled('movies'))feeds.push('movies');
 if(enabled('premieres')||enabled('movies'))feeds.push('premieres');
 if(enabled('recent'))feeds.push('recent');
 if(enabled('trailers'))feeds.push(...Object.keys(studios));
 if(enabled('episodes'))for(let i=0;i<=8;i++)feeds.push(localISO(now,i));
 const rows=[];
 for(const key of Object.keys(board.cache))if(/^film:\d/.test(key)&&daysOut(Date.parse(key.slice(5)+'T12:00:00'),now)<-2)delete board.cache[key];
 for(const src of feeds){
  const key='film:'+src;
  const data=getFeed(key,(/^\d/.test(src)?48:studios[src]?12:18)*hour);
  if(data&&now-data.at<7*24*hour)rows.push(...data.rows)
 }
 const unique=new Map(),videos=new Map();
 for(const r of rows){
  if(!enabled(r.type))continue;
  if(r.type==='episodes'&&!personal.match(r)&&board.series?.length&&!board.series.some(q=>r.id.includes(idFor(q))))continue;
  if(r.type==='trailers'){if(!videos.has(r.id)||videos.get(r.id).t<r.t)videos.set(r.id,r);continue}
  const d=daysOut(r.t,now);
  if(d>(r.type==='episodes'?8:70)||d<-(r.type==='episodes'?0:10)||d<0&&!enabled('recent'))continue;
  const score=r.score+(board.series?.some(q=>r.id.includes(idFor(q)))?200:0)+(r.update>now-7*24*hour?100:0)+(d===0?26:Math.max(0,15-Math.abs(d)))+(r.type==='premieres'?8:0);
  const prev=unique.get(r.id);
  if(prev?.type==='premieres'&&r.type==='episodes'&&daysOut(prev.t,now)>=0)continue;
  if(prev?.type==='episodes'&&r.type==='episodes'&&prev.t<=r.t)continue;
  if(!prev||prev.type==='episodes'&&r.type==='episodes'||prev.score<score||r.type==='premieres'&&prev.type==='episodes'&&d>=0)
   unique.set(r.id,{...r,score,image:posterSource(r.image)||posterSource(prev?.image),video:r.video||prev?.video})
 }
 for(const [id,v] of videos){
  if(daysOut(v.t,now)<-10||v.t>now)continue;
  const item=unique.get(id);
  if(item){item.video=v.video;item.image=item.image||v.image;item.extra='New '+v.extra;item.score+=24}
  else if(!rows.some(r=>r.id===id&&r.type!=='trailers'&&daysOut(r.t,now)>70))unique.set(id,v)
 }
 const featured=[],used=new Set(),posters=new Map();
 for(const r of rows)if(posterSource(r.image))posters.set((['episodes','premieres'].includes(r.type)?'tv:':'film:')+r.id,r.image);
 const groups=Object.keys(categories).map(type=>[...unique.values()].filter(x=>x.type===type).sort((a,b)=>b.score-a.score||Math.abs(a.t-now)-Math.abs(b.t-now)));
 const list=[];
 // Show saved shows first, including the start of their eight-day window.
 if(board.series.length)groups[2].sort((a,b)=>a.t-b.t);

 for(let index=0;groups.some(g=>g.length>index);index++)for(const g of groups){
  const r=g[index];if(!r)continue;
  const d=daysOut(r.t,now),trailer=r.type==='trailers',date=new Date(r.t).toLocaleDateString('en-US',{month:'short',day:'numeric'});
  const tag=trailer?'New '+r.extra:r.update>now-7*24*hour?'Date changed':d===0?'Today':d<0?'Just released':r.announced>now-3*24*hour?'Announced':d===1?'Tomorrow':'In '+d+' days';
  const entry=personal.match(r);
  if(!entry&&list.length>=32)continue;
  const image=entry?.image||posterSource(r.image)||posters.get((['episodes','premieres'].includes(r.type)?'tv:':'film:')+r.id);
  const card={id:r.id,name:entry?.name||r.name,tag,image,video:r.video,info:[!trailer&&r.extra,date,r.platform].filter(Boolean).join(' · ')};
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
 return mixed.length?mixed:[{tag:'Movies & TV',name:!feeds.length?'Choose categories':feeds.some(k=>requests.has('film:'+k))?'Loading releases…':'No listings available',info:'Choose categories to personalize this banner'}]
}
