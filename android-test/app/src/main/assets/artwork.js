// Shared, bounded request cache for Home, My List and banner artwork.
function artworkLoader(api,images,failed,callbacks,next,online,result){
 const flights=new Map(),imageLimit=api.compactArt?.()?9:14;
 function requestArt(key,cb){
  if(images.has(key)){cb(images.get(key));return}
  if(!online()||!api.listImage||failed.get(key)>Date.now()){cb('');return}
  if(flights.has(key)){flights.get(key).push(cb);return}
  const ticket=next(),waiters=[cb];flights.set(key,waiters);
  const timer=setTimeout(()=>result(ticket,''),30000);
  callbacks.set(ticket,data=>{
   clearTimeout(timer);flights.delete(key);
   const src=data?'data:image/jpeg;base64,'+data:'';
   if(src){
    failed.delete(key);
    if(images.size>=imageLimit)images.delete(images.keys().next().value);
    images.set(key,src)
   }else{
    if(failed.size>=64)failed.delete(failed.keys().next().value);
    failed.set(key,Date.now()+60000)
   }
   for(const done of waiters)done(src)
  });
  api.listImage(ticket,key.slice(1),key[0]==='b')
 }
 return {requestArt,flights}
}
