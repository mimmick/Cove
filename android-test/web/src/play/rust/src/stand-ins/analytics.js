// Lets pages call Google Analytics without sending anything. Links that wait for it still open.
(()=>{
 const nothing=()=>{},tracker={get:nothing,set:nothing,send:nothing};
 const name=window.GoogleAnalyticsObject||'ga',before=window[name]&&window[name].q||[];
 const ga=function(...args){
  const last=args[args.length-1];
  if(typeof last==='function'){try{last(tracker)}catch(_){}}
  else if(last&&typeof last.hitCallback==='function')setTimeout(last.hitCallback,1)
 };
 Object.assign(ga,{create:()=>tracker,getByName:()=>tracker,getAll:()=>[tracker],remove:nothing,loaded:true});
 window[name]=ga;for(const args of before)ga(...args)
})();
