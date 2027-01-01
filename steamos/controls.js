(()=>{
 const player=!!document.getElementById('address')
 let active=true
 if(player)$('reveal').onclick=()=>deck.input('bar')
 deck.listen((name,...a)=>{
  if(player){
   if(name==='updates')updatePanel(a[1],a[2],false,(title,text,rows)=>{
    show(title,[words(text),list([...rows,['Close',shut]].map(([label,act])=>[label,'',act]))])
   },id=>{shut();cove('install',id)})
   if(name==='overlay'){
    const fold=a[0]&&!a[1]
    $('reveal').hidden=!fold;document.body.classList.toggle('folded',fold)
    if(fold&&padBar)navigateBar(false)
    setOverlay(...a)
   }
   if(name==='paint')paint(a[0])
   if(name==='select')navigateBar(true)
   if(name==='address')address()
   if(name==='error')say(a[0])
   return
  }
  if(name==='appsChanged')refresh()
  if(name==='get')Win.get(a[0])
  if(name==='toast')toast(a[0])
  if(name==='updates')Win.updates(...a)
  if(name==='progress')Win.progress(...a)
  if(name==='result')myList.result(...a)
  if(name==='cloud')CoveProfiles.result(...a)
  if(name==='pin')Win.pin(...a,0)
  if(name==='source')Win.source(...a)
  if(name==='episode'||name==='sourceChange'){
   const titles=JSON.parse(Cove.library()),t=titles.find(x=>x.id===a[0])
   if(!t)return
   if(name==='episode'){t.season=a[1];t.episode=a[2];t.watched=false}
   else{t.url=a[1];delete t.preferred;delete t.matches;t.sourceChanged=Date.now()}
   t.updated=Date.now();Cove.saveLibrary(JSON.stringify(titles));CoveProfiles.touch(titles,true);myList.cloudChanged(titles)
  }
  if(name==='pause'||name==='resume'){
   active=name==='resume';sportFocus(active);CoveProfiles.focus(active);myList.visible(active)
   if(active){Win.used();syncSites();myList.homeState()}
  }
 })
 const held=new Map()
 function step(){
  if(!active||document.hidden)return
  const pad=Array.from(navigator.getGamepads()).find(Boolean)
  if(!pad){held.clear();return}
  const now=performance.now(),cursor=player&&!open&&!padBar&&!Keys.on
  if(cursor){
   const speed=x=>Math.abs(x)>.24?Math.sign(x)*Math.pow((Math.abs(x)-.24)/.76,1.4):0
   const dx=speed(pad.axes[0])*27,dy=speed(pad.axes[1])*27,scroll=-Math.round(speed(pad.axes[3])*90)
   if(dx||dy||scroll)deck.input('move',[dx,dy,scroll])
  }
  for(const [i,k] of [[0,23],[1,4],[2,82],[3,2],[4,-1],[5,1],[9,82],[10,'shift'],[12,19],[13,20],[14,21],[15,22]]){
   const down=pad.buttons[i]?.pressed||!cursor&&[pad.axes[1]<-.55,pad.axes[1]>.55,pad.axes[0]<-.55,pad.axes[0]>.55][i-12]
   if(!down){
    if(held.delete(i)&&!player&&i===0)releaseOK()
    continue
   }
   if(held.has(i)&&(i<12||held.get(i)>now))continue
   held.set(i,now+(held.has(i)?120:380))
   if(Keys.on){Keys.key(({2:'back',3:'space',4:'left',5:'right',9:'done'})[i]||k);continue}
   if(player){
    if(i===9||i===3){deck.input('bar');continue}
    if(open||padBar)key(k)
    else if(i===12||i===1)deck.input('bar')
    else if(i===0)deck.input('click')
    else if(i>=13)deck.input('key',({0:'Space',13:'Down',14:'Left',15:'Right'})[i])
   }else{
    Win.pad(false);inputDevice('pad')
    if([3,4,5].includes(i))shortcutInput(k)
    else if(i!==10)press(k)
   }
  }
 }
 let poll
 const begin=()=>{if(!poll)poll=setInterval(step,33)}
 addEventListener('gamepadconnected',begin)
 addEventListener('gamepaddisconnected',()=>{if(!Array.from(navigator.getGamepads()).some(Boolean)){clearInterval(poll);poll=null;held.clear()}})
 if(Array.from(navigator.getGamepads()).some(Boolean))begin()
})()
function askWait(){}
