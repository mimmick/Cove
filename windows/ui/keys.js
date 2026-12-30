'use strict';
// The on-screen keyboard for controllers, in Cove and Cove Player. It edits a line of its own, or types into a web page.
const Keys=(()=>{
 const PAGES=[['1234567890','qwertyuiop',"asdfghjkl'",'zxcvbnm,.?'],['1234567890','!@#$%^&*()','-_=+[]{}\\|','~`:;"<>/€£']];
 const root=document.createElement('div');root.id='keys';root.hidden=true;root.setAttribute('role','dialog');root.setAttribute('aria-label','On-screen keyboard');
 const head=document.createElement('div'),grid=document.createElement('div'),foot=document.createElement('div');
 head.className='line';grid.className='grid';foot.className='foot';root.append(head,grid,foot);document.body.append(root);
 let o=null,text='',caret=0,all=false,page=0,shift=0,row=1,at=0,rows=[],sony=false;
 const letters=()=>[...text];
 function line(){
  const label=document.createElement('small'),v=document.createElement('span'),mark=document.createElement('i'),list=letters().map(c=>o.kind==='password'&&!o.page?'•':c);
  label.textContent=o.label||'Type here';mark.className='caret';
  if(all&&list.length){v.className='all';v.textContent=list.join('')}
  else v.append(list.slice(0,caret).join(''),mark,list.slice(caret).join(''));
  head.replaceChildren(label,v);
  if(all)v.scrollLeft=0;else v.scrollLeft=Math.max(0,mark.offsetLeft-v.offsetLeft-v.clientWidth*.7)
 }
 function draw(){
  const upper=c=>shift&&!page?c.toUpperCase():c;
  rows=PAGES[page].map(r=>[...r].map(c=>({show:upper(c),put:upper(c)})));
  rows.push([{show:shift>1?'⇪':'⇧',name:'Shift',act:'shift',wide:1.5,on:shift>0},{show:page?'abc':'#+=',name:page?'Letters':'Symbols',act:'page',wide:1.5},
   {show:'@',put:'@'},{show:'.com',put:'.com',wide:1.3},{show:'Space',act:'space',wide:3},{show:'‹',name:'Move left',act:'left'},{show:'›',name:'Move right',act:'right'},
   {show:'⌫',name:'Delete',act:'back',wide:1.3},{show:'Clear',act:'clear',wide:1.3},{show:o.enter||'Done',act:'done',wide:2,main:true}]);
  grid.replaceChildren(...rows.map((r,y)=>{
   const line=document.createElement('div');
   line.append(...r.map((k,x)=>{
    const b=document.createElement('button');b.type='button';b.tabIndex=-1;b.textContent=k.show;if(k.name)b.ariaLabel=k.name;b.style.flexGrow=k.wide||1;
    b.classList.toggle('on',!!k.on);b.classList.toggle('main',!!k.main);
    // The page that is typed into keeps the focus.
    b.onmousedown=e=>e.preventDefault();b.onclick=e=>{e.stopPropagation();row=y;at=x;press(k)};k.box=b;return b
   }));
   return line
  }));
  point()
 }
 function point(){for(const r of rows)for(const k of r)k.box.classList.toggle('at',k===rows[row][at])}
 function change(list,to){text=list.join('');caret=to;all=false;line()}
 function put(s){
  if(o.page){o.send({text:s});return}
  const list=all?[]:letters(),to=all?0:caret,add=[...s];
  if(o.cap&&list.length+add.length>o.cap)return;
  list.splice(to,0,...add);change(list,to+add.length)
 }
 const PAGE={back:'Backspace',left:'ArrowLeft',right:'ArrowRight',clear:'Clear'};
 function act(a){
  if(a==='shift'){shift=(shift+1)%3;draw()}
  else if(a==='page'){page=1-page;draw()}
  else if(a==='space')put(' ');
  else if(a==='done'){const {done}=o,v=text;if(o.page){o.send({key:'Enter'});if(o.kind==='area')return}close();done?.(v)}
  else if(o.page)o.send({key:PAGE[a]});
  else if(a==='clear')change([],0);
  else if(a==='back'){if(all)change([],0);else if(caret){const list=letters();list.splice(caret-1,1);change(list,caret-1)}}
  else change(letters(),all?(a==='left'?0:letters().length):Math.max(0,Math.min(letters().length,caret+(a==='left'?-1:1))))
 }
 function press(k){
  if(k.act){act(k.act);point();return}
  put(k.put);if(shift===1&&!page){shift=0;draw()}else point()
 }
 function move(k){
  if(k===21||k===22){const n=rows[row].length;at=(at+(k===21?-1:1)+n)%n}
  else{
   const r=rows[row][at].box.getBoundingClientRect(),x=r.left+r.width/2;row=(row+(k===19?-1:1)+rows.length)%rows.length;
   const off=q=>{const b=q.box.getBoundingClientRect();return Math.max(b.left-x,x-b.right,0)*1000+Math.abs(b.left+b.width/2-x)};
   at=rows[row].reduce((best,q,n)=>off(q)<off(rows[row][best])?n:best,0)
  }
  point()
 }
 function close(){o=null;root.hidden=true;document.body.classList.remove('typing')}
 function cancel(){const s=o;if(!s)return;close();s.cancel?.()}
 const NAMES=[['A','X','Y','LB RB','B','Start'],['Cross','Square','Triangle','L1 R1','Circle','Options']];
 addEventListener('keydown',e=>{
  if(!o)return;
  const a={Backspace:'back',ArrowLeft:'left',ArrowRight:'right',Enter:'done'}[e.key];
  if(e.key==='Escape')cancel();else if(a)act(a);else if([...e.key].length===1&&!e.ctrlKey&&!e.altKey)put(e.key);else return;
  e.preventDefault();e.stopImmediatePropagation()
 },true);
 return{
  get on(){return !!o},cancel,
  /** What the controller says: 19 to 22 move, 23 presses, 4 closes, and words for its other buttons. */
  key(k){if(!o)return;if(k===4)cancel();else if(k===23)press(rows[row][at]);else if(typeof k==='number')move(k);else act(k)},
  open(s){
   o=s;text=String(s.value||'');caret=letters().length;all=!s.page&&caret>0;page=0;shift=0;row=s.kind==='number'||s.kind==='tel'?0:1;at=0;sony=!!s.sony;
   const n=NAMES[+sony];foot.textContent=n[0]+' type   ·   '+n[1]+' delete   ·   '+n[2]+' space   ·   '+n[3]+' move   ·   L3 shift   ·   '+n[5]+' '+(s.enter||'done').toLowerCase()+'   ·   '+n[4]+' close';
   root.hidden=false;document.body.classList.add('typing');draw();line();return root.offsetHeight
  },
  /** The page's own field after a key. */
  value(v){if(!o?.page)return;text=String(v.value||'');caret=v.caret??letters().length;line()}
 }
})();
