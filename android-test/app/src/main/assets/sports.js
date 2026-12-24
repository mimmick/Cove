// One deadline for every visible league. Sports focus bypasses only the idle gate.
let sportTimer=0,idleFrom=Date.now(),nextPoll=Infinity,sportsFocused=true;
const intervalMs=60000,focusedMs=30000,marks=new Map(),waitingMarks=new Map();
let markTicket=0;
function onHome(){
 return tab===0&&livePage&&sportsFocused&&!document.hidden&&!studio&&!menu&&!move&&board.on[0]
}
function scoresAllowed(){return onHome()&&(banner===0||Date.now()-idleFrom>4000)}
function liveInterval(){return banner===0?focusedMs:intervalMs}
function resumeScores(){
 cancelScores();
 if(onHome()&&banner===0)drawRibbons(1);else sportInput()
}
function planScores(){
 clearTimeout(sportTimer);
 if(!onHome())return;
 const at=banner===0?nextPoll:Math.max(idleFrom+4100,nextPoll);
 if(Number.isFinite(at))sportTimer=setTimeout(()=>{if(onHome())refreshBoard(1)},Math.max(25,at-Date.now()))
}
function cancelScores(){
 let dropped=false;
 for(const [key,r] of requests)if(r.home){requests.delete(key);dropped=true}
 if(dropped&&native&&Cove.pauseScores)Cove.pauseScores()
}
function sportInput(){
 idleFrom=Date.now();
 if(onHome()&&banner===0)return;
 cancelScores();
 if(tab===0&&board.on[0]){nextPoll=idleFrom+4100;planScores()}
}
function sportFocus(v){sportsFocused=v;resumeScores()}
document.addEventListener('visibilitychange',resumeScores);
for(const event of ['pointerdown','wheel','keyup'])document.addEventListener(event,sportInput,{passive:true});
function scoreFeed(key,ttl){
 const data=board.cache[key],now=Date.now();
 if(!scoresAllowed()){nextPoll=Math.min(nextPoll,Math.max(now+1000,idleFrom+4100));return data}
 const value=getFeed(key,ttl,true);
 if(ttl===intervalMs||ttl===focusedMs){
  const deadline=requests.get(key)?.started||value?.at||now;
  nextPoll=Math.min(nextPoll,Math.max(now+25,failures[key]||0,deadline+ttl))
 }
 return value
}
function teamMark(url){
 if(!url||!/^https:\/\/a\.espncdn\.com\/i\/[\w./-]+\.png$/.test(url))return '';
 return url
}
function badgeInfo(league,json,sides,score,running,done){
 if(league.startsWith('mma/'))return {brand:teamMark(json.leagues?.[0]?.logos?.[0]?.href)||'https://a.espncdn.com/i/teamlogos/leagues/500/'+league.split('/')[1]+'.png'};
 if(sides.length!==2||sides.some(x=>!x.team))return {};
 const pair=sides.map((x,i)=>{
  const t=x.team;
  return {logo:teamMark(t.logos?.[0]?.href||t.logo),long:t.shortDisplayName||t.displayName||t.abbreviation,
    abbr:t.abbreviation||t.shortDisplayName||t.displayName,points:(running||done)&&score[i]!=null?' '+score[i]:''}
 });
 if(sides[0].homeAway==='home')pair.reverse();
 return {pair}
}
function logoReady(ticket,data){
 const url=waitingMarks.get(ticket);waitingMarks.delete(ticket);if(!url)return;
 if(marks.size>=32)marks.delete(marks.keys().next().value);
 marks.set(url,data?'data:image/png;base64,'+data:'');
 for(const img of document.querySelectorAll('.teamMark'))if(img.dataset.url===url)showMark(img,url)
}
function showMark(img,url){
 const src=marks.get(url);
 if(src){img.onerror=()=>img.remove();img.src=src;img.hidden=false}
 else if(src===''||!native||!Cove.poster)img.remove();
 else if(!Array.from(waitingMarks.values()).includes(url)){
  waitingMarks.set(--markTicket,url);Cove.poster(url,markTicket)
 }
}
function addMark(node,url){
 if(!url)return;
 const img=document.createElement('img');img.hidden=true;img.className='teamMark';img.alt='';img.dataset.url=url;
 node.appendChild(img);showMark(img,url)
}
function sportsTitle(node,card,both){
 if(card.brand){const text=node.textContent;node.textContent='';addMark(node,card.brand);node.appendChild(document.createTextNode(text));return}
 if(!card.pair?.some(x=>x.logo))return;
 node.textContent='';node.classList.add('matchLine');
 card.pair.forEach((x,i)=>{
  if(i)el(node,'versus',x.points?'•':'vs');
  addMark(node,x.logo);el(node,'teamName',both||x.points?x.abbr:x.long);
  if(x.points)el(node,'points',x.points)
 })
}

// Preserve the idle gate during continuous movement without resetting the timer on every pixel.
let lastPointerPoll=-Infinity;
document.addEventListener('pointermove',()=>{
 if(tab!==0||!board.on[0]||banner===0)return;
 const now=Date.now();
 if(now-lastPointerPoll>=80||now<lastPointerPoll){lastPointerPoll=now;sportInput()}
 else idleFrom=now
},{passive:true});
