// Keep the original prompt so a device switch needs no grid redraw.
let inputKind='remote';
const platformGuides=!!window.Cove?.nativeGuides?.();
const deviceLabel=document.createElement('span');
deviceLabel.className='deviceLabel';
deviceLabel.textContent='Remote';
document.querySelector('footer')?.prepend(deviceLabel);
function promptText(text){
 if(inputKind==='remote')return text;
 if(inputKind==='touch')return touchText(text);
 if(inputKind==='mouse')return mouseText(text);
 return inputKind==='pad'?padText(text,'X','A','B'):inputKind==='ps'?padText(text,'□','✕','○'):
  text.replace(/Hold OK/g,'F2').replace(/\bOK\b/g,'Enter').replace(/\bBack\b/g,'Esc').replace('Right to browse','→ to browse')
}
function padText(text,edit,ok,back){return text.replace(/Hold OK/g,edit).replace(/\bOK\b/g,ok).replace(/\bBack\b/g,back).replace('Arrows','Stick')}
// Swipes act as the wheel and a long press as the right button, so the mouse hints fit once renamed.
function touchText(text){
 return mouseText(text).replace(/Shift \+ wheel( across)?/gi,'Swipe sideways').replace(/Right-click/g,'Hold').replace(/\bClick/g,'Tap').replace(/\bPoint to\b/g,'Tap')
  .replace(/Wheel or \+/g,'Swipe or +').replace(/Wheel/g,'Swipe')
}
function mouseText(text){
 if(text==='Right to browse')return 'Click a tile to browse';
 if(text.startsWith('Right for '))return 'Click a poster or control';
 if(text.startsWith('↑ ↓ Episode'))return 'Wheel or + / − Episode  ·  Shift + wheel Season  ·  Click Menu  ·  Right-click Finish';
 if(text.includes('toggle description'))return 'Click to reveal or hide the description';
 if(text.includes('↑ or ← Description'))return text.startsWith('OK to adjust')?'Click the counter to enable editing':'Click to update watched status';
 if(text.includes('Hold OK to edit'))return text.split('   ·')[0].replace('OK','Click')+'  ·  Right-click to edit  ·  Wheel to scroll';
 if(text.includes('↓ Posters'))return 'Click to select  ·  Right-click for sidebar';
 if(text.includes('↓ Description'))return text.split('   ·')[0].replace('OK','Click');
 if(text.includes('Back to finish'))return 'Wheel to browse  ·  Click to open  ·  Right-click to customize';
 if(/^[←→]  [SM]/.test(text))return 'Point to '+text.slice(3);
 if(text.startsWith('↓'))return text.includes('Movies')?'Point to Movies & TV':'Point to apps to return';
 if(text.startsWith('Arrows to move'))return 'Wheel to move  ·  Shift + wheel across  ·  Click to save  ·  Right-click to cancel';
 return text.replace(/←\s*→\s*Adjust\s*·\s*/,'').replace(/←\s*→/g,'Wheel')
  .replace(/Hold OK/g,'Right-click').replace(/Back for menu/,'Wheel to scroll')
  .replace(/\bOK\b/g,'Click').replace(/\bBack\b/g,'Right-click')
}
function hintFor(node,text){
 if(node.promptSource===text&&node.promptDevice===inputKind&&node.textContent===node.guideText)return;
 node.promptDevice=inputKind;
 if(node.promptSource==null)node.setAttribute('data-guide','');
 node.promptSource=text;
 const value=promptText(text);node.guideText=value;
 if(node.textContent===value)return;
 const parts=value.split(/(\b(?:Hold OK|Right-click|Shift \+ [Ww]heel|Click|Wheel|Enter|Esc|F2|OK|Back|Left|Right|Arrows|Stick|Swipe sideways|Swipe|Hold|Tap|A|B|X)\b|[↑↓←→✕○□]|\+ \/ −)/g);
 const content=document.createDocumentFragment();
 parts.forEach((part,i)=>{
  if(!part)return;
  const item=i%2?document.createElement('kbd'):document.createTextNode(part);
  if(i%2){item.className='guideKey';item.textContent=part}
  content.appendChild(item)
 });
 node.textContent="";node.append(content)
}
function inputDevice(kind){
 if(kind===inputKind)return;
 inputKind=kind;
 deviceLabel.textContent=({remote:'Remote',pad:'Controller',ps:'Controller',touch:'Touch',keyboard:'Keyboard',mouse:'Mouse'})[kind];
 document.querySelectorAll('[data-guide]').forEach(n=>{
  if(n.promptSource!=null)hintFor(n,n.promptSource)
 })
}
if(!platformGuides)for(const event of ['wheel','pointerdown','mousedown','pointermove','contextmenu'])document.addEventListener(event,e=>{if(e.pointerType!=='touch')inputDevice('mouse')},{capture:true,passive:true});
document.addEventListener('keydown',e=>{
 if(platformGuides||e.repeat)return;
 inputDevice(e.key.startsWith('Gamepad')?'pad':e.key.startsWith('TV')||e.key==='Select'?'remote':'keyboard')
},true);

// Swiping scrolls like the wheel and a long press is a right click, the same on every WebView.
// Follow the element that was touched, because a redraw can remove it.
let touching=false,pressedLong=false;
document.addEventListener('touchstart',e=>{
 if(!platformGuides)inputDevice('touch');
 const node=e.target,first=e.touches[0];
 pressedLong=false;
 if(e.touches.length>1||node.matches?.('input,textarea'))return;
 let x=first.clientX,y=first.clientY,axis='';
 const step=Math.max(24,innerHeight*.07);touching=true;
 const send=event=>(node.isConnected?node:document.elementFromPoint(x,y)||document.body).dispatchEvent(event);
 const hold=setTimeout(()=>{pressedLong=true;send(new MouseEvent('contextmenu',{clientX:x,clientY:y,bubbles:true,cancelable:true}))},550);
 const move=m=>{
  const t=m.touches[0],dx=x-t.clientX,dy=y-t.clientY,far=Math.max(Math.abs(dx),Math.abs(dy));
  if(far>12)clearTimeout(hold);
  if(pressedLong)return;
  if(!axis&&far>=step)axis=Math.abs(dx)>Math.abs(dy)?'x':'y';
  const d=axis==='x'?dx:dy;if(!axis||Math.abs(d)<step)return;
  x=t.clientX;y=t.clientY;
  send(new WheelEvent('wheel',{deltaX:axis==='x'?d:0,deltaY:axis==='y'?d:0,bubbles:true,cancelable:true}))
 };
 const end=()=>{touching=false;clearTimeout(hold);node.removeEventListener('touchmove',move);node.removeEventListener('touchend',end);node.removeEventListener('touchcancel',end)};
 node.addEventListener('touchmove',move,{passive:true});node.addEventListener('touchend',end);node.addEventListener('touchcancel',end)
},{passive:true});
// The WebView may send its own menu event for the same press, and a click when the finger lifts.
document.addEventListener('contextmenu',e=>{if(touching&&e.isTrusted){e.preventDefault();e.stopImmediatePropagation()}},true);
document.addEventListener('click',e=>{if(pressedLong&&e.isTrusted){pressedLong=false;e.preventDefault();e.stopImmediatePropagation()}},true);
document.addEventListener('pointerdown',e=>{if(e.pointerType!=='touch')pressedLong=false},true);
