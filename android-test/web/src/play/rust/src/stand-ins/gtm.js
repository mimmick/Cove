// Google Tag Manager without tags. Pages that wait for an event callback go on.
(()=>{
 window.ga=window.ga||(()=>{});
 const layer=window.dataLayer=window.dataLayer||[];
 const answer=item=>{const f=item&&(item.eventCallback||item[2]&&item[2].event_callback);if(typeof f==='function')setTimeout(f,1)};
 layer.push=(...items)=>{items.forEach(answer);return layer.length};
 layer.forEach(answer);
 const hide=layer.hide;if(hide&&typeof hide.end==='function'){try{hide.end()}catch(_){}hide.end=()=>{}}
})();
