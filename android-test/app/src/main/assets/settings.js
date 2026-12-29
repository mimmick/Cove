function settingsItems(){
 const groups=[
  ['Profiles',[{id:'@profiles',name:'Profiles · '+CoveProfiles.name(),glyph:'◉'}]],
  ['Appearance',[
   {id:'@look',name:'Appearance',glyph:'◐'},
   {id:'@grid',name:'Grid · '+layoutName(layout),glyph:'▦'},
   {id:'@tileStyle',name:'Visual styles',glyph:'◈'},
   {id:'@dash',name:'Dashboard',glyph:'▥'}]],
  ['Home',[
   {id:'@banners',name:'Banners',glyph:'▤'},
   {id:'@sports',name:'Sports banner',glyph:'★'},
   {id:'@cinema',name:'Movies & TV',glyph:'✦'},
   {id:'@watch',name:'Continue watching',glyph:'▷'}]],
  ['Media',[
   {id:'@detect',name:'Detect shows',glyph:'◉'},
   {id:'@files',name:'Scan local media',glyph:'♫'},
   {id:'@gallery',name:'Gallery settings',glyph:'▧'},
   {id:'@ambient',name:'Start screensaver',glyph:'☾'}]],
  ['Device',[
   {id:'@home',name:'Change home screen',glyph:'⌂'},
   {id:'@settings',name:'Google TV settings',glyph:'⚙'}]],
  ['Updates',[
   {id:'@check',name:'Check for updates',glyph:'↓'},
   {id:'@channel',name:'Cove TV releases: '+(native&&Cove.beta(false)?'Beta':'Stable'),glyph:'⚑'},
   {id:'@browserChannel',name:'Browser releases: '+(native&&Cove.beta(true)?'Beta':'Stable'),glyph:'⚑'},
   {id:'@browser',name:'Browser version: '+(native&&Cove.playBrowser()?'Google Play':'GitHub'),glyph:'◍'},
   {id:'@auto',name:'Auto checks: '+(native&&Cove.automatic()?'On':'Off'),glyph:'↻'},
   {id:'@mute',name:'Startup prompts: '+(native&&Cove.muted()?'Off':'On'),glyph:'◉'},
   {id:'@repo',name:'Repository · Versions',glyph:'⌘'}]],
  ['History',[
   {id:'@clear',name:'Clear recents',glyph:'↺'}]],
 ];
 return groups.flatMap(([section,rows])=>rows.map(item=>({...item,section})))
}
