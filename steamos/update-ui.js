function updatePanel(packages,error,gameOnly,showPanel,install){
 if(error)return showPanel('Update check failed',error,[])
 const size=u=>Math.ceil(u.size/1048576)+' MB'
 const status=u=>u.label+' · '+(!u.version?'Release unavailable':!u.installed?'Not installed':u.installed==='Unknown'?'Unknown installed version':u.newer?u.installed+' → '+u.version:u.installed+' · Up to date')
 function offer(id){
  const selected=packages.filter(u=>id==='all'?u.newer:u.id===id)
  const restart=selected.some(u=>u.id==='apps')
  const text=warning+selected.map(u=>u.label+' '+u.version+(u.preview?' (preview)':'')+' · '+size(u)).join('\n')+
   '\nClose any running games.'+(restart?' Cove will close and restart. Current playback will stop.':' Both games will appear in Cove.')
  const label=id==='all'?'Update all':restart?'Update and restart':selected[0].optional?'Install both games':'Update both games'
  showPanel(restart?'Update and restart?':'The Line-Up',text,[[label,()=>install(id)]])
 }
 const warning=packages.some(u=>u.fallback)?'Live check unavailable. Only the bundled game download is listed.\n':''
 const games=packages.find(u=>u.id==='games')
 if(gameOnly&&games.optional)return offer('games')
 const rows=[]
 if(packages.every(u=>u.newer))rows.push(['Update all',()=>offer('all')])
 for(const u of packages){
  if(u.newer)rows.push([u.id==='apps'?'Update Cove and Player':'Update both games',()=>offer(u.id)])
  if(u.optional)rows.push(['Install both games',()=>offer('games')])
 }
 showPanel('Updates',warning+packages.map(status).join('\n'),rows)
}
