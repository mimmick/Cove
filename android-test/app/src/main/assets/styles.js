const styleDefaults=[
 {round:1,accent:0,zoom:1,depth:1,fill:0,outline:0,art:1},
 {round:2,accent:0,zoom:2,depth:1,fill:0,shine:2,opacity:1,art:1}
];
let styles=styleDefaults.map((d,i)=>({...d,...prefs.styles?.[i]}));
const tones=['White','Ice','Mint','Rose','Gold','Lilac',...spectrumNames];
const accents=['#fff','#7ddfff','#61ffd6','#ff9dbf','#ffdb80','#dcc1ff',...spectrumInk];
const fills=['Cove','Midnight','Ocean','Forest','Ember','Slate',...spectrumNames];
const colors=['84,33,143','14,21,50','15,83,139','14,87,75','125,43,39','55,65,85',...spectrumRGB];
const speeds=[0,6,12,20,30,60];
const durations=['Manual','6 seconds','12 seconds','20 seconds','30 seconds','1 minute'];
board.design=[0,1].map(i=>({speed:board.auto?2:0,theme:0,size:1,count:1,art:1,detail:1,...board.design?.[i]}));
let editor=null;
const targets=['Tile grid','Continue watching','My List','Sports','Movies & TV','Web shortcuts'];
const scopes=['body','#grid .watchTile','#library','#ribbons .ribbon:not(.cinema)','#ribbons .ribbon.cinema','#grid .webtile'];
const levels=Array.from({length:21},(_,n)=>n*10+'%');
function tintRGB(rgb,s){
 if(s.saturation===10&&s.brightness===10)return rgb;
 const [r,g,b]=rgb.split(',').map(Number),gray=.213*r+.715*g+.072*b;
 return [r,g,b].map(x=>Math.min(255,Math.max(0,Math.round((gray+(x-gray)*s.saturation/10)*s.brightness/10)))).join(',')
}
const commonFields=[
 ['Corners','round',['Square','Soft','Rounded','Pillowy']],
 ['Focus color','accent',tones],['Focus ring','weight',['Dashboard','Normal','Thin','Bold']],
 ['Focus zoom','zoom',['None','Small','Medium','Large']],
 ['Shadow','depth',['Off','Light','Deep']],['Border','outline',['None','Soft','Bright']],
 ['Tint','fill',fills],['Opacity','opacity',['12%','29%','55%','80%','Solid']],
 ['Tint brightness','brightness',levels],['Tint saturation','saturation',levels],
 ['Shine','shine',['Off','Subtle','Normal','Bright']],['Focus glow','glow',['Off','Subtle','Bright']],['Label size','labelSize',['Small','Normal','Large','Extra large']]
];
function resolved(i,t){
 const base=styles[i];
 return {glow:0,labelSize:1,brightness:10,saturation:10,weight:0,outline:0,opacity:i?1:4,shine:0,...base,...base.parts?.[t]}
}
function tileStyle(){
 const i=+look.glass;
 const rules=scopes.map((selector,t)=>{
  const s=resolved(i,t),rgb=tintRGB(s.fill?colors[s.fill]:i?'7,12,36':colors[0],s);
  const alpha=[.12,.29,.55,.8,1][s.opacity];
  const shine=dash.eco?0:[0,.45,1,1.55][s.shine];
  const vars={
   focusGlow:dash.eco?'0 0 transparent':['0 0 transparent','0 0 .65vw '+accents[s.accent]+'77','0 0 1.3vw '+accents[s.accent]+'bb'][s.glow],labelScale:[.9,1,1.1,1.2][s.labelSize],cornerSize:[0,.46,1.04,1.65][s.round]+'vw',ring:accents[s.accent],
   weight:[.29,.18,.4][s.weight?s.weight-1:dash.ring]+'vw',
   lift:dash.eco?1:[1,1.014,1.024,1.034][s.zoom],
   depth:dash.eco?'0 0 transparent':['0 0 transparent','0 .35vw .75vw #02061555','0 .5vw 1vw #020615aa'][s.depth],
   surface:'rgba('+rgb+','+alpha+')',finish:shine,
   rim:['transparent','#ffffff44','#ffffff99'][s.outline],
   fit:[75,80,90,100][s.art]+'%',
   wash:'rgba('+rgb+','+(s.fill?alpha*.46:alpha*.16)+')',
   gloss:'rgba(255,255,255,'+shine*.18+')'
  };
  return selector+',#sample [data-part="'+t+'"]{'+Object.entries(vars).map(([k,v])=>'--'+k+':'+v).join(';')+'}'
 }).join('\n');
 const sheet=$('#sharedStyles');if(sheet.textContent!==rules)sheet.textContent=rules
}
function stylePreview(t){
 document.body.classList.add('bannerPreview');
 const sample=$('#sample');sample.textContent='';
 el(sample,'sampleTitle','FOCUS PREVIEW   /   '+targets[t].toUpperCase());
 const card=el(sample,'styleCard');
 card.dataset.part=t;
 if(t===3||t===4){
  card.classList.add('ribbon','focus');if(t===4)card.classList.add('cinema');
  ribbonStyle(card,t-3);
  for(const [tag,label] of [['em',t===3?'NBA':'In 6 days'],['b',t===3?'Thunder at Nuggets':'Across the Summit'],['small','Friday  ·  7:30 PM']]){
   const line=document.createElement(tag);line.textContent=label;card.appendChild(line)
  }
 }else if(t===5)websiteArt(card,{name:'Web shortcut',design:1});
 else{
  el(card,'sampleGlyph',t===1?'▶':t===2?'☆':'▦');
  el(card,'',t===1?'Continue watching':t===2?'My List':'Apps')
 }
}
function ribbonStyle(node,i){
 const s=board.design[i];node.dataset.part=i+3;
 const hue=spectrum[s.theme-5]?.[1];
 node.style.backgroundImage=hue==null?'':'linear-gradient(120deg,hsl('+hue+',60%,12%),hsl('+(hue+16)+',57%,29%))';
 node.dataset.theme=s.theme;node.dataset.size=s.size;node.dataset.detail=s.detail;
}
function openEditor(kind,i){
 editor={kind,i,target:0,row:0,section:null,before:JSON.stringify({dash,styles,glass:look.glass,design:board.design,on:board.on})};
 document.body.classList.add('tuning');drawEditor()
}
function finishEditor(commit){
 const prev=JSON.parse(editor.before),tiles=editor.kind==='tiles',dashboard=editor.kind==='dash';
 if(!commit){Object.assign(dash,prev.dash);styles=prev.styles;look.glass=prev.glass;board.design=prev.design;board.on=prev.on}
 if(dashboard)applyDash();
 editor=null;document.body.classList.remove('tuning','bannerPreview','dashPreview');$('#look').textContent='';$('#sample').textContent='';applyLook();
 if(commit){if(tiles||dashboard)save();else storeBoard();toast('Changes saved')}
 render();scheduleBoard()
}
function allEditorFields(){
 const {kind,i}=editor;
 if(kind==='dash')return dashFields;
 if(kind==='tiles'){
  const t=editor.target;
  return [['Apply to','target',targets],['Tile mode','mode',['Standard','Glass']],
   ...commonFields.map(([label,k,values])=>[label,k,t?['Follow grid',...values]:values]),
   ...(!t?[['Art · 4×3 / 5×4','art',['75%','80%','90%','100%']]]:[]),
   [t?'Follow grid for all':'Reset this mode','reset'],['Save changes','save']]
 }
 return [['Banner','mode',['Sports','Movies & TV']],['Show on Home','on',['Off','On']],['Rotation','speed',durations],
 ['Surface','theme',['Original','Midnight','Glass','Ocean','Plum',...spectrumNames]],['Text size','size',['Small','Normal','Large']],
 ['Card counter','count',['Off','On']],['Details','detail',['Off','On']],
 ...(i?[['Poster artwork','art',['Off','On']]]:[]),['Choose content','content'],['Save changes','save']]
}
const styleGroups={tiles:[['Target & mode','▦',['target','mode']],['Shape & focus','◇',['round','accent','weight','zoom','depth','outline','glow']],['Surface & artwork','◐',['fill','opacity','brightness','saturation','shine','art','labelSize']]],dash:[['Display & layout','▦',['time','date','gap','ring']],['Navigation','↔',['hold','hover','wheel','ends']],['Performance','◷',['eco']]],banners:[['Visibility & rotation','◷',['mode','on','speed']],['Visual appearance','◐',['theme','size','count','detail','art']]]};
function editorGroups(){const all=allEditorFields(),configured=styleGroups[editor.kind]||styleGroups.banners,used=new Set(configured.flatMap(g=>g[2]));const groups=configured.filter(g=>all.some(f=>g[2].includes(f[1])));const extras=all.filter(f=>f[2]&&!used.has(f[1])).map(f=>f[1]);return extras.length?[...groups,['Other options','⚙',extras]]:groups}
function editorFields(){
 const all=allEditorFields(),groups=editorGroups();
 return editor.section===null?[...groups.map((g,i)=>[g[0],'group.'+i]),...all.filter(f=>!f[2])]:[...all.filter(f=>groups[editor.section][2].includes(f[1])),['Back','back']]
}
function drawEditor(){
 const root=$('#look'),{kind,i,row}=editor,tiles=kind==='tiles',s=kind==='dash'?dash:tiles?styles[i]:board.design[i];
 root.classList.remove('denseStyles');root.textContent='';const h=document.createElement('h1');h.textContent=kind==='dash'?'Dashboard':tiles?'Visual styles':'Banners';root.appendChild(h);
 if(kind==='dash'){applyDash();applyLook();document.body.classList.add('dashPreview')}
 else if(tiles){
  look.glass=!!i;applyLook();
  document.body.classList.toggle('bannerPreview',!!editor.target);
  $('#sample').textContent='';
  if(editor.target)stylePreview(editor.target)
 }
 else{
  document.body.classList.add('bannerPreview');
  const preview=$('#sample');preview.textContent='';
  el(preview,'sampleTitle','PREVIEW   /   '+(board.on[i]?'VISIBLE ON HOME':'HIDDEN ON HOME'));
  const node=el(preview,'ribbon'+(i?' cinema':''));ribbonStyle(node,i);
  if(i&&s.art){const img=document.createElement('img');img.className='poster ready';img.src='data:image/svg+xml,'+encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="160" height="240"><rect width="160" height="240" fill="#463264"/><circle cx="95" cy="84" r="46" fill="#ffb878"/><path fill="#272044" d="M0 169L48 79L88 143L123 101L160 161V240H0Z"/><text x="80" y="187" font-family="sans-serif" text-anchor="middle" fill="white" font-size="16">ACROSS THE</text><text x="80" y="215" font-family="sans-serif" text-anchor="middle" fill="white" font-size="28">SUMMIT</text></svg>');node.appendChild(img)}
  for(const [tag,text] of [['em',(i?'In 6 days':'NBA')+(s.count?'    1 / 5':'')],['b',i?'Across the Summit':'Thunder at Nuggets'],['small',i?'Season 2  ·  Friday':'Tomorrow  ·  7:30 PM']]){
   const part=document.createElement(tag);part.textContent=text;node.appendChild(part)
  }
 }
 const container=editor.section===null?el(root,'customMenuGrid'):root;
 editorFields().forEach(([label,key,options],n)=>{
  if(editor.section===null){const icon=key.startsWith('group.')?editorGroups()[Number(key.slice(6))][1]:key==='save'?'✓':key==='reset'?'↺':'▤';groupTile(container,label,icon,n===row,()=>{editor.row=n;editorKey(23)});return}
  const r=el(container,'setting'+(n===row?' focus':''),label);
  if(options){
   const t=editor.target;
   const v=key==='target'?t:key==='mode'?i:key==='on'?+board.on[i]:
    tiles?(t?(s.parts?.[t]?.[key]??-1)+1:resolved(i,0)[key]):s[key];
   const a=document.createElement('span');stepArrows(a,options[v],d=>{editor.row=n;editorKey(d<0?21:22)});r.appendChild(a);
   if(key==='accent'){const dot=document.createElement('i');dot.style.background=accents[resolved(i,t).accent];a.prepend(dot)}
  }
  r.onclick=()=>{editor.row=n;editorKey(23)}
 });
 const hint=document.createElement('small');hintFor(hint,!tiles&&editorFields()[row][1]==='content'?'OK  Save and choose content   ·   Back  Cancel':'←  →  Adjust    ·    OK  Select    ·    Back  Cancel');root.appendChild(hint)
}
function editorKey(k){
 if(k===4){if(editor.section!==null){editor.row=editor.section;editor.section=null;drawEditor()}else finishEditor(false);return}
 const fields=editorFields(),{i,kind,row}=editor,tiles=kind==='tiles';
 if(editor.section===null&&[19,20,21,22].includes(k)){editor.row=choiceStep(row,k,fields.length,2);drawEditor();return}
 if(k===19||k===20){
  editor.row=Math.max(0,Math.min(fields.length-1,row+(k===19?-1:1)));
  const rows=$('#look').querySelectorAll('.setting');rows[row].classList.remove('focus');rows[editor.row].classList.add('focus');
  hintFor($('#look small'),fields[editor.row][1]==='content'?'OK  Save and choose content   ·   Back  Cancel':'←  →  Adjust    ·    OK  Select    ·    Back  Cancel');return
 }
 if(![21,22,23].includes(k))return;
 const [,key,options]=fields[row];
 if(!options&&k!==23)return;
 if(key.startsWith('group.')){editor.section=Number(key.slice(6));editor.row=0;drawEditor();return}
 if(key==='back'){editorKey(4);return}
 if(key==='save'||key==='content'){finishEditor(true);if(key==='content')openStudio(i);return}
 if(key==='reset'&&kind==='dash')Object.keys(dash).forEach(k=>dash[k]=0);
 else if(key==='reset'&&editor.target){if(styles[i].parts)delete styles[i].parts[editor.target]}
 else if(key==='reset')styles[i]={...styleDefaults[i],parts:styles[i].parts};
 else if(key==='target')editor.target=(editor.target+targets.length+(k===21?-1:1))%targets.length;
 else if(key==='mode')editor.i=1-i;
 else if(key==='on')board.on[i]=!board.on[i];
 else if(tiles){
  const t=editor.target,base=styles[i];
  if(t&&!base.parts)base.parts={};
  const dest=t?(base.parts[t]||(base.parts[t]={})):base;
  const current=t?(dest[key]??-1)+1:resolved(i,0)[key];
  const next=(current+options.length+(k===21?-1:1))%options.length;
  if(t&&!next)delete dest[key];else dest[key]=next-(t?1:0)
 }
 else{const s=kind==='dash'?dash:board.design[i];s[key]=(s[key]+options.length+(k===21?-1:1))%options.length}
 drawEditor()
}

tileStyle()
