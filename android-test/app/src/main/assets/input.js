// Keep the original prompt so a device switch needs no grid redraw.
let inputKind='remote';
const platformGuides=!!window.Cove?.nativeGuides?.();
const deviceLabel=document.createElement('span');
deviceLabel.className='deviceLabel';
deviceLabel.textContent='Remote';
document.querySelector('footer').prepend(deviceLabel);
function promptText(text){
 if(inputKind==='remote')return text;
 if(inputKind==='mouse'){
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
 return inputKind==='pad'?text.replace(/Hold OK/g,'X').replace(/\bOK\b/g,'A').replace(/\bBack\b/g,'B').replace('Arrows','Stick'):
  text.replace(/Hold OK/g,'F2').replace(/\bOK\b/g,'Enter').replace(/\bBack\b/g,'Esc').replace('Right to browse','→ to browse')
}
function hintFor(node,text){
 if(node.promptSource===text&&node.promptDevice===inputKind&&node.textContent===node.guideText)return;
 node.promptDevice=inputKind;
 if(node.promptSource==null)node.setAttribute('data-guide','');
 node.promptSource=text;
 const value=promptText(text);node.guideText=value;
 if(node.textContent===value)return;
 const parts=value.split(/(\b(?:Hold OK|Right-click|Shift \+ [Ww]heel|Click|Wheel|Enter|Esc|F2|OK|Back|Left|Right|Arrows|Stick|A|B|X)\b|[↑↓←→]|\+ \/ −)/g);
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
 deviceLabel.textContent=({remote:'Remote',pad:'Controller',keyboard:'Keyboard',mouse:'Mouse'})[kind];
 document.querySelectorAll('[data-guide]').forEach(n=>{
  if(n.promptSource!=null)hintFor(n,n.promptSource)
 })
}
if(!platformGuides)for(const event of ['wheel','pointerdown','mousedown','pointermove','contextmenu'])document.addEventListener(event,()=>inputDevice('mouse'),{capture:true,passive:true});
document.addEventListener('keydown',e=>{
 if(platformGuides||e.repeat)return;
 inputDevice(e.key.startsWith('Gamepad')?'pad':e.key.startsWith('TV')||e.key==='Select'?'remote':'keyboard')
},true);
