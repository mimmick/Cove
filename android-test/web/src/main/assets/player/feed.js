function startLite(){
 const match=domain=>location.hostname===domain||location.hostname.endsWith('.'+domain);
 const yt=match('youtube.com'), netflix=match('netflix.com');
 const cards='.video-card,.movie-card,.poster-card,[data-video-preview]'+(yt?',ytd-rich-item-renderer,ytd-thumbnail,ytm-video-with-context-renderer,ytm-compact-video-renderer':netflix?',.title-card,.slider-item,.billboard-row':'');
 // Skip feed helpers entirely on text-only search pages.
 if(match('lite.duckduckgo.com'))return;
 const touched=new WeakSet(), seen=new WeakSet();
 const queue=new Set();
 let frame=0,firstImages=0;
 function suspended(){return document.hidden||!!document.fullscreenElement}
 function preview(v){
  if(suspended())return false;
  return v.muted&&!v.srcObject&&!v.controls&&!touched.has(v)&&!document.fullscreenElement&&
   document.pictureInPictureElement!==v&&!v.closest('[role=dialog],.html5-video-player,[data-uia=video-canvas]')&&v.closest(cards);
 }
 const watch=new IntersectionObserver(entries=>{
  for(const e of entries){
   const v=e.target;
   if(!e.isIntersecting&&!v.paused&&preview(v))v.pause();
   if(v.paused||!v.isConnected||!preview(v))watch.unobserve(v);
  }
 });
 document.addEventListener('pointerdown',e=>{
  if(!e.isTrusted||!(e.target instanceof Element))return;
  const card=e.target.closest(cards);
  if(card)for(const v of card.querySelectorAll('video'))touched.add(v);
 },true);
 document.addEventListener('play',e=>{
  if(e.target instanceof HTMLVideoElement&&preview(e.target))watch.observe(e.target);
 },true);
 for(const name of ['pause','emptied'])document.addEventListener(name,e=>{if(e.target instanceof HTMLVideoElement)watch.unobserve(e.target)},true);
 // Avoid synchronous layout reads. Gecko chooses which lazy images are close to view.
 function optimize(el){
  if(!el.isConnected)return;
  if(el instanceof HTMLImageElement){
   if(seen.has(el)||!el.closest(cards))return;
   seen.add(el);
   if(el.fetchPriority==='high')return;
   if(!el.hasAttribute('decoding'))el.decoding='async';
   if(++firstImages>12 && !el.complete && !el.hasAttribute('loading'))el.loading='lazy';
  }else if(preview(el)){
   if(!el.paused)watch.observe(el);
   else if(!el.autoplay&&!el.currentTime&&!el.readyState)el.preload='none';
  }
 }
 // Walk large feeds incrementally. Avoid retaining a NodeList of every poster.
 let walker=null,branch=null,rescan=false,observed=null;
 function schedule(){
  if(!frame&&!suspended())frame=requestAnimationFrame(flush)
 }
 function flush(){
  frame=0;
  if(suspended())return;
  let nodes=260,media=24;
  while(nodes-->0&&media>0){
   if(!walker){
    if(!queue.size)break;
    branch=queue.values().next().value;queue.delete(branch);
    if(!branch.isConnected)continue;
    walker=document.createTreeWalker(branch,NodeFilter.SHOW_ELEMENT);
   }
   const el=walker.currentNode;
   if(el instanceof HTMLImageElement||el instanceof HTMLVideoElement){optimize(el);media--}
   if(!walker.nextNode()){walker=null;branch=null}
  }
  if(rescan&&!walker){rescan=false;queue.clear();if(observed?.isConnected)queue.add(observed)}
  if(queue.size||walker)schedule()
 }
 function enqueue(node){
  if(!(node instanceof Element)||!node.isConnected||suspended())return;
  if(queue.size>=96&&observed)rescan=true;
  else queue.add(node);
  schedule()
 }
 const feed=new MutationObserver(records=>{
  for(const r of records)for(const n of r.addedNodes)enqueue(n);
 });
 function scan(){
  if(suspended())return;
  const root=document.querySelector(yt?'ytd-rich-grid-renderer,ytm-browse,ytm-section-list-renderer':netflix?'.lolomo,.mainView':'.video-grid,.movie-grid,[data-media-feed]');
  if(root){observed=root;enqueue(root);feed.observe(root,{subtree:true,childList:true});}
  else if(document.querySelector(cards))enqueue(document.documentElement);
 }
 function init(){
  const style=document.createElement('style');
  style.textContent=cards.split(',').map(s=>s+' img').join(',')+'{transition:none!important;animation:none!important}'+
   (yt?'ytd-watch-flexy #cinematics{visibility:hidden!important}ytd-comment-thread-renderer,ytm-comment-thread-renderer{content-visibility:auto;contain-intrinsic-size:auto 112px}':'');
  document.head?.appendChild(style);
  scan();
 }
 if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',init,{once:true});else init();
 function stop(){watch.disconnect();feed.disconnect();queue.clear();walker=branch=observed=null;rescan=false;if(frame)cancelAnimationFrame(frame);frame=0}
 function refresh(){stop();if(!suspended())scan()}
 document.addEventListener('visibilitychange',refresh);
 document.addEventListener('fullscreenchange',refresh);
 addEventListener('pagehide',stop);
 addEventListener('pageshow',e=>{if(e.persisted)scan()});
}
