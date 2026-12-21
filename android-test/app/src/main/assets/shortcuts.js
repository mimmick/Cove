const Shortcut=(()=>{
 const icons=Object.keys(objects).concat(['Diamond','Dot','Triangle','Star shape','Hexagon','Arc','Initial'],Object.keys(extraMarks));
 const groups=["Film", "Anime & games", "Sports & music", "Fantasy & art", "Travel", "Nature", "Devices", "Library & social", "Daily life", "Tools & shapes"];
 const order=["Clapperboard", "Film", "FilmReel", "Projector", "Popcorn", "Tickets", "Ticket", "Tv", "MonitorPlay", "Video", "Camera", "Captions", "Theater", "Drama", "Cast", "Image", "FoxMask", "Torii", "Shuriken", "Ramen", "Origami", "Sword", "Cat", "Eye", "Gamepad2", "Joystick", "Dice5", "Puzzle", "Ghost", "Bot", "Smile", "Glasses", "Basketball", "Football", "Volleyball", "Goal", "Target", "Trophy", "Medal", "Dumbbell", "Bike", "Flag", "Headphones", "Music", "Guitar", "Radio", "Mic", "Podcast", "Castle", "WizardHat", "Swords", "WandSparkles", "ScrollText", "Crown", "Shield", "Gem", "Flame", "Zap", "Moon", "Star", "Palette", "Brush", "BookOpen", "Scissors", "Car", "Truck", "Bus", "TrainFront", "TrainTrack", "Plane", "PlaneTakeoff", "Ship", "Sailboat", "Globe", "Map", "Compass", "Navigation", "MapPin", "Tent", "Rocket", "Sun", "CloudRain", "Snowflake", "Umbrella", "Mountain", "Trees", "Leaf", "Flower2", "PawPrint", "Dog", "Bird", "Fish", "Apple", "Pizza", "Coffee", "Utensils", "Cpu", "Keyboard", "Mouse", "Smartphone", "Laptop", "Monitor", "Printer", "Speaker", "Disc3", "HardDrive", "Wifi", "Bluetooth", "Plug", "Battery", "Satellite", "RadioTower", "LibraryBig", "Newspaper", "GraduationCap", "FileText", "Folder", "Bookmark", "Search", "Cloud", "Mail", "MessageCircle", "Phone", "Users", "Heart", "Bell", "Calendar", "Clock", "House", "Building2", "Briefcase", "Store", "ShoppingCart", "Gift", "CreditCard", "Wallet", "Package", "Hospital", "Stethoscope", "Pill", "Baby", "Watch", "AlarmClock", "Calculator", "Settings", "Wrench", "Hammer", "Flashlight", "Lightbulb", "AlarmSmoke", "Lock", "KeyRound", "Telescope", "Diamond", "Dot", "Triangle", "Star shape", "Hexagon", "Arc", "Initial"].map(n=>icons.indexOf(n));
 const names=['Ocean','Violet','Berry','Lagoon','Sunset','Indigo','Plum','Sky','Forest','Gold','Cherry','Slate','Mint','Coral','Azure','Night',...spectrumNames];
 const hues=[202,264,334,166,18,230,285,189,132,42,354,218,151,9,211,250,...spectrum.map(x=>x[1])];
 const fields=[['Icon',icons],['Color',names],['Pattern',['Gradient','Stripes','Orbit','Echo','Slant','Prism','Split','Solid']],['Icon color',['White','Ice','Mint','Rose','Gold','Lilac','Ink',...spectrumNames]],['Icon size',['Small','Medium','Large']],['Layout',['Above title','Beside title','Icon only','Title only']],['Brightness',['15%','25%','Dim','40%','Normal','54%','Bright','68%','75%']],['Saturation',['Default','0%','15%','30%','45%','60%','75%','90%','100%']]];
 const typeFields=[['Font',['Default','Light sans','Serif','Monospace','Condensed','Cursive']],['Size',['Normal','Small','Medium','Large','Extra large']],['Weight',['Default','Light','Regular','Bold','Black']],['Style',['Normal','Italic']],['Case',['Original','UPPERCASE','lowercase','Capitalize']],['Spacing',['Normal','Tight','Wide','Extra wide']],['Text color',['White','Ink',...spectrumNames]],['Shadow',['Default','Off','Soft','Strong']]];
 const legacy=[160,16,8,7,3,4,3],modern=[...fields,...typeFields].map(x=>x[1].length);
 const offset=5161008;
 // Keep original Dim / Normal / Bright IDs in stored designs.
 const lights=[3,4,0,5,1,6,2,7,8];
 function pack(a){
  const old=a.every((x,i)=>i<7?x<legacy[i]:!x),bases=old?legacy:modern;
  return (old?48:offset)+bases.reduceRight((v,b,i)=>v*b+(a[i]||0),0)
 }
 function unpack(n){
  if(n<48)return [133+Math.floor(n/8),n%8,1+Math.floor(n/8),0,1,0,1];
  const old=n<offset;n-=old?48:offset;
  return (old?legacy:modern).map(b=>{const v=n%b;n=Math.floor(n/b);return v})
 }
 function titleStyle(t,a,layout){
  const [font=0,size=0,weight=0,italic=0,casing=0,spacing=0,ink=0,shadow=0]=a.slice(8);
  Object.assign(t.style,{
   fontFamily:['inherit','sans-serif-light,sans-serif','serif','monospace','"Roboto Condensed",sans-serif-condensed,sans-serif','cursive'][font],
   fontSize:(layout===3?21:15)*[1,.76,1.12,1.28,1.5][size]+'cqh',
   fontWeight:[font===1?300:600,300,400,700,900][weight],fontStyle:italic?'italic':'normal',
   textTransform:['none','uppercase','lowercase','capitalize'][casing],
   letterSpacing:[0,-.04,.06,.12][spacing]+'em',color:['white','#101324',...spectrumInk][ink],
   textShadow:['','none','0 .06em .16em #0009','0 .08em .12em #000,0 0 .22em #000'][shadow]
  })
 }
 const cache=new Map();
 function mark(i,label){
  if(cache.has(i))return cache.get(i).cloneNode(true);
  const box=document.createElement('span');box.className='symbol';
  if(i===139)box.textContent=(Array.from(label.trim())[0]||'?').toUpperCase();
  else{
   let path=objects[icons[i]]||extraMarks[icons[i]];
   if(i>=133&&i<139){
    const shapes=['M12 2L22 12 12 22 2 12Z','M12 3a9 9 0 1 0 .01 0Z','M12 3L22 20H2Z','M12 1Q13 11 23 12Q13 13 12 23Q11 13 1 12Q11 11 12 1Z','M7 3H17L22 12 17 21H7L2 12Z','M3 12H21A9 9 0 0 1 3 12Z'];
    path='<path fill="'+(i===137?'none':'currentColor')+'" d="'+shapes[i-133]+'"/>'+(i===138?'<circle cx="12" cy="12" r="9"/>':'')
   }
   if(i===0)path='<path fill="currentColor" stroke="none" fill-rule="evenodd" d="M7 5Q3 5 2 10L.7 17Q.5 20 3.4 20Q5 20 8 16H16Q19 20 20.6 20Q23.5 20 23.3 17L22 10Q21 5 17 5L14 5.6H10ZM6.4 8H8V10H10V11.6H8V13.6H6.4V11.6H4.4V10H6.4ZM15 11a1.15 1.15 0 1 0 .001 0ZM18 8.5a1.15 1.15 0 1 0 .001 0Z"/>';
   if(i===1)path='<path fill="currentColor" stroke="none" fill-rule="evenodd" d="M2 10H22V20Q22 22 20 22H4Q2 22 2 20ZM4 11L6 14H9L7 11ZM11 11L13 14H16L14 11ZM18 11L20 14H21V11ZM2 9L1 5L20 1L21 5ZM5 7.5L8 6.9L9 4L6 4.6ZM12 6L15 5.4L16 2.6L13 3.2Z"/>';
   box.innerHTML='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round">'+path+'</svg>'
  }
  if(i!==139){if(cache.size>=32)cache.delete(cache.keys().next().value);cache.set(i,box.cloneNode(true))}
  return box
 }
 function paint(node,label,a){
  const [icon,color,p,ink,size,layout,light]=a,h=hues[color],l=[33,47,61,15,25,40,54,68,75][light]-(color===15&&light<3?21:0),sat=[color===11?17:78,0,15,30,45,60,75,90,100][a[7]||0];
  node.classList.add('webtile','customSite');node.dataset.arrange=layout;
  const base='hsl('+h+','+sat+'%,'+l+'%)';
  node.style.background=p===7?base:'linear-gradient(137deg,'+base+',hsl('+((h+32)%360)+','+sat+'%,'+Math.max(8,l-26)+'%))';
  node.style.setProperty('--pattern',['none','repeating-linear-gradient(90deg,#fff1 0 7%,transparent 7% 17%)','radial-gradient(circle at 27% 40%,#fff2 0 16%,transparent 17%)','repeating-radial-gradient(circle at 75% 50%,#fff2 0 2%,transparent 3% 10%)','linear-gradient(130deg,#fff2 45%,transparent 45%)','conic-gradient(#fff2,transparent,#fff2,transparent,#fff2)','linear-gradient(90deg,#fff2 50%,transparent 50%)','none'][p]);
  if(layout!==3){
   const m=mark(icon,label);m.style.color=['white','#9deaff','#7cffce','#ffbcdc','#ffdd80','#dfbeff','#11152b',...spectrumInk][ink];
   m.style.fontSize=([30,43,54][size]+(layout===2?16:0))+'cqh';node.appendChild(m)
  }
  if(layout!==2){const t=document.createElement('span');t.className='siteTitle';titleStyle(t,a,layout);t.textContent=label;node.appendChild(t)}
 }
 function edit(root,label,n,done){
  let a=unpack(n),row=0,cursor=-1,typing=false;
  while(a.length<modern.length)a.push(0);
  function add(parent,cls,txt=''){const e=document.createElement('div');e.className=cls;e.textContent=txt;parent.appendChild(e);return e}
  function hover(node,index,grid){
   node.siteHover=()=>{
    if(typeof dash!=='undefined'&&dash.hover||index===(grid?cursor:row))return;
    root.querySelector('.selected')?.classList.remove('selected');
    node.classList.add('selected');
    if(grid){cursor=index;hintFor(root.querySelector('.siteHelp'),hintText())}
    else row=index
   }
  }
  function draw(){
   root.textContent='';const panel=add(root,'sitePanel');
   add(panel,'siteOver','COVE   /   WEBSITE SHORTCUT');
   const list=add(panel,'siteChoices');
   const sample=add(panel,'siteSample');paint(sample,label,typing&&a[5]===2?a.map((v,i)=>i===5?3:v):a);
   if(cursor>=0){
    sample.remove();panel.querySelector('.siteOver').textContent='CHOOSE ICON';
    list.classList.add('iconGrid');
    order.forEach((id,i)=>{
     if(i%16===0)add(list,'iconGroup',groups[i/16]);
     const cell=add(list,'siteOption'+(i===cursor?' selected':''));
     cell.appendChild(mark(id,label));cell.title=icons[id];cell.setAttribute('aria-label',icons[id]);
     hover(cell,i,true);cell.onclick=()=>{cursor=i;key(23)}
    });
    hintFor(add(panel,'siteHelp'),hintText())
   }else{
    const choices=typing?[...typeFields,['Done']]:[...fields,['Title formatting  ›'],['Shuffle'],['Save tile']];
    if(typing)panel.querySelector('.siteOver').textContent='WEBSITE SHORTCUT   /   TITLE';
    choices.forEach(([name,values],i)=>{
     const btn=add(list,'siteOption'+(i===row?' selected':''),name);
     if(values)add(btn,'siteValue',!typing&&i===0?icons[a[0]]+'  ›':'‹  '+values[!typing&&i===6?lights.indexOf(a[6]):a[i+(typing?8:0)]]+'  ›');
     hover(btn,i,false);btn.onclick=()=>{row=i;key(23)}
    });
    hintFor(add(panel,'siteHelp'),'←  →  Adjust     ·     OK  Select     ·     Back  Cancel')
   }
  }
  function hintText(){return icons[order[cursor]].replace(/([a-z])([A-Z])/g,'$1 $2')+'    ·    OK to choose    ·    Back to cancel'}
  function key(k){
   const previous=cursor,oldRow=row;
   if(cursor>=0){
    if(k===4||k===23){if(k===23)a[0]=order[cursor];cursor=-1}
    else if(k===19&&cursor<16||k===20&&cursor>=144)return;else cursor=Math.max(0,Math.min(icons.length-1,cursor+({19:-16,20:16,21:-1,22:1}[k]||0)))
   }else if(typing&&(k===4||k===23&&row===8)){typing=false;row=8;draw();return}
   else if(k===4)return done(null);
   else if(k===19||k===20){const count=typing?9:11;row=(row+count+(k===19?-1:1))%count}
   else if(typing){
    if(row<8&&[21,22,23].includes(k)){const index=row+8,len=modern[index];a[index]=(a[index]+len+(k===21?-1:1))%len}
   }
   else if(k===23&&row===10)return done(pack(a));
   else if(k===23&&row===9)a.splice(0,8,Math.floor(Math.random()*160),Math.floor(Math.random()*32),Math.floor(Math.random()*8),0,1,0,1,0);
   else if(k===23&&row===8){typing=true;row=0;draw();return}
   else if(!row&&k===23)cursor=order.indexOf(a[0]);
   else if(!row&&(k===21||k===22))a[0]=order[(order.indexOf(a[0])+(k===21?159:1))%160];
   else if(row===6&&[21,22,23].includes(k))a[6]=lights[(lights.indexOf(a[6])+(k===21?8:1))%9];
   else if(row<8&&[21,22,23].includes(k))a[row]=(a[row]+fields[row][1].length+(k===21?-1:1))%fields[row][1].length;
   if(previous>=0&&cursor>=0){
    if(previous===cursor)return;
    const list=root.querySelector('.iconGrid').children;
    const cell=n=>list[n+1+Math.floor(n/16)];
    cell(previous).classList.remove('selected');cell(cursor).classList.add('selected');
    hintFor(root.querySelector('.siteHelp'),hintText());return
   }
   if(oldRow!==row){
    const cells=root.querySelectorAll('.siteOption');
    cells[oldRow].classList.remove('selected');cells[row].classList.add('selected');return
   }
   draw()
  }
  draw();return key
 }
 function shuffle(n){
  const a=unpack(n);a[0]=Math.floor(Math.random()*160);a[1]=Math.floor(Math.random()*32);a[2]=Math.floor(Math.random()*8);
  return pack(a)
 }
 return {edit,paint,pack,unpack,shuffle}
})();
// Clear the transient mouse outline when the remote takes over.
let mouseTarget=null;
function remoteFocus(){
 mouseTarget?.classList.remove('mouseTarget');mouseTarget=null;
 document.body.classList.remove('mouseActive')
}
function pointCove(target){
 inputDevice('mouse');
 const node=target?.closest?.('.siteOption,.choice,.setting,.pick,.ribbon,nav>div,#grid .tile,.libPoster,.heroAction,.libBtn,.libHero');
 if(!node){if(mouseTarget)remoteFocus();return}
 if(mouseTarget===node)return;
 mouseTarget?.classList.remove('mouseTarget');mouseTarget=node;
 node.classList.add('mouseTarget');document.body.classList.add('mouseActive');
 if(node.siteHover)node.siteHover();
 else if(typeof launcherHover==='function')launcherHover(node)
}
window.coveHover=(x,y)=>pointCove(document.elementFromPoint(x*innerWidth,y*innerHeight));
function mouseMove(e){if(!platformGuides&&!e.buttons&&e.pointerType!=='touch')pointCove(e.target)}
document.addEventListener(window.PointerEvent?'pointermove':'mousemove',mouseMove,{passive:true});
document.addEventListener('keydown',remoteFocus,true);
window.addEventListener('blur',remoteFocus);
