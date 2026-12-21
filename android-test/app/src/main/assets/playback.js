// Read only labels supplied for foreground playback. Never fetch a media URL.
function browserGuess(e,saved){
 const candidates=[];
 for(const raw of [e.media,e.page,e.file,e.album]){
  if(!raw||raw.includes('://'))continue;
  const text=raw.replace(/\.(mp4|mkv|webm|m4v)$/i,'').replace(/[._]+/g,' ').replace(/^\s*(watch|stream)\s+/i,'').replace(/\s+(online|free|1080p|720p|2160p)\b.*$/i,'').trim();
  const match=text.match(/\b(?:s(?:eason)?\s*(\d{1,3})[\s,:|–-]*e(?:p(?:isode)?)?\.?\s*#?(\d{1,4})|(\d{1,3})x(\d{1,4})|ep(?:isode)?\.?\s*#?(\d{1,4}))\b/i);
  let name=(match?text.slice(0,match.index):text).split(/\s+[|–—]\s+/)[0].replace(/[\s:|,·–—-]+$/,'').trim();
  if(name.length>100||/^(video|stream|player|playback|untitled|advertisement|movie|[a-f0-9]{14,}|\d*)$/i.test(name))name='';
  candidates.push({name,season:+(match?.[1]||match?.[3]||0),episode:+(match?.[2]||match?.[4]||match?.[5]||0)})
 }
 const meta=candidates.find(c=>c.season&&c.episode&&c.name)||candidates.find(c=>c.episode);
 const name=meta?.name||candidates.find(c=>c.name)?.name||'';
 const guess={...e,name,season:meta?.season||0,episode:meta?.episode||0};
 const norm=s=>s?.normalize('NFKC').toLowerCase().replace(/\s+/g,' ').trim();
 guess.labels=candidates.map(c=>c.name).filter(Boolean);
 const hits=saved.filter(t=>[t.name,t.originalName].some(n=>n&&norm(n)===norm(name)));
 const t=hits[0];
 guess.conflict=candidates.some(c=>c.episode&&(c.episode!==guess.episode||c.season&&c.season!==guess.season));
 guess.review=hits.length!==1||!meta?.name||!guess.season||t.type!=='series'||!(t.seasons?.[guess.season]>=guess.episode)||
 candidates.some(c=>c.episode&&(c.name&&norm(c.name)!==norm(name)||c.episode!==guess.episode||c.season&&c.season!==guess.season));
 return guess
}

// Collect separate title and subtitle clues without treating a year as an episode.
function titleClues(e){
 const labels=new Set(e.labels||[]);
 for(const field of [e.name,e.episodeName,e.media,e.page,e.file,e.album]){
  if(!field||field.includes('://'))continue;
  const text=field.slice(0,250).replace(/\.(mp4|webm|m4v|mkv)$/i,'').replace(/[._]+/g,' ').replace(/^\s*(watch|stream)\s+/i,'').trim();
  const marker=/\b(?:s(?:eason)?\s*#?(\d{1,3})[\s,:|·–—-]*(?:e(?:p(?:isode)?)?\s*#?(\d{1,4}))?|(\d{1,2})\s*x\s*(\d{1,3})|e(?:p(?:isode)?)?\s*#?(\d{1,4}))\b/ig;
  const parts=text.replace(marker,(_,s,n,x,y,ep)=>{
   const season=+(s||x||0),episode=+(n||y||ep||0);
   if(season&&e.season&&season!==e.season||episode&&e.episode&&episode!==e.episode)e.conflict=true;
   if(season)e.season=season;
   if(episode)e.episode=episode;
   return ' | '
  }).split(/\s+[–—-]\s+|\s*[|·:]\s*/);
  for(const part of parts){
   const val=part.replace(/^[\s–—-]+|[\s–—-]+$/g,'');
   if(val&&val.length<=100)labels.add(val)
  }
 }
 e.labels=[...labels];return e
}
