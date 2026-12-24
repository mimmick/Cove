// Short labels that say what is playing, read once when the player asks. They stay on this TV.
// a: the page address, A: the episode chosen in the page's own list, b: headings, c: sharing details.
function readClues(){
 const out=[],seen=new Set();
 const add=(rank,value)=>{
  const text=String(value||'').replace(/\s+/g,' ').trim().slice(0,160);
  if(text.length<2||out.length>=24||seen.has(text)||/^(next|previous|prev|up next|related|recommended|similar|more|coming)\b|\b(next|previous) (episode|ep)\b/i.test(text))return;
  seen.add(text);out.push(rank+text)
 };
 const code=(s,e,rank='a')=>add(rank,(s?'Season '+Number(s)+' ':'')+'Episode '+Number(e));
 try{
  const q=new URLSearchParams(location.search),s=q.get('season')||q.get('s'),e=q.get('episode')||q.get('ep')||q.get('e');
  if(/^\d{1,4}$/.test(e||''))code(/^\d{1,3}$/.test(s||'')?s:0,e);
  let path=location.pathname+(location.hash.startsWith('#/')?location.hash.slice(1):'');
  try{path=decodeURIComponent(path)}catch(_){}
  const m=path.match(/(?:season|[^a-z]s)[-_/ ]?(\d{1,3})[-_/ ]*(?:episode|ep|e)[-_/ ]?(\d{1,4})(?!\d)/i)||path.match(/\/(?:tv|show|shows|series|watch|embed)\/(?:[^/]+\/)*?(\d{1,3})[/-](\d{1,4})\/?$/i);
  if(m)code(m[1],m[2]);
  for(const part of path.split('/').slice(-2))if(/[a-z]{3}.*[-_ ]/i.test(part))add('a',part.replace(/\.\w{2,5}$/,'').replace(/[-_+]+/g,' '))
 }catch(_){}
 let season=0,episode=0,looked=0;
 for(const el of document.querySelectorAll('[aria-current]:not([aria-current="false"]),[aria-selected="true"],option:checked,.active,.current,.playing,.selected')){
  if(++looked>200)break;
  if(el.childElementCount>12)continue;
  let near='';
  for(let n=el,i=0;n&&i<4;n=n.parentElement,i++)near+=' '+n.id+' '+(n.getAttribute('class')||'')+' '+(n.getAttribute('name')||'')+' '+(n.getAttribute('aria-label')||'');
  const text=(el.textContent||'').trim().slice(0,160);
  if(/(^|[^a-z])(eps?|episodes?)([^a-z]|$)/i.test(near)||/episode/i.test(near)){
   // "4. Down" and "Episode 4" carry a number. "4 Days Out" is a title.
   const first=(el.firstElementChild?.textContent||'').trim();
   const lead=/^\d{1,4}$/.test(first)&&text.startsWith(first)?[first,first]:
    text.match(/^(?:episode|ep|e)\s*[.#]?\s*(\d{1,4})(?!\d)\s*[.:)|·–—-]?\s*/i)||text.match(/^#?(\d{1,4})\s*(?:[.:)|·–—-]\s*|$)/);
   if(lead&&!episode)episode=+lead[1];
   // The number is sent below with its season, so it cannot be taken for another one.
   add('A',lead?text.slice(lead[0].length):text)
  }else if(/season/i.test(near)||/^season\s*\d+/i.test(text)){
   const n=text.match(/\d{1,3}/);if(n&&!season)season=+n[0]
  }
 }
 if(episode)code(season,episode,'A');
 let heads=0;
 for(const el of document.querySelectorAll('h1,h2')){if(++heads>6)break;add('b',el.textContent)}
 for(const el of document.querySelectorAll('meta[property="og:title"],meta[name="twitter:title"],meta[itemprop="name"]'))add('c',el.content);
 return out
}
