// The part of the ad blocker that runs in pages: it hides leftover ad boxes and runs the small helpers
// that filter lists ask for by name. Written for Cove. Nothing here is copied from uBlock Origin.
(()=>{
 let info=null;
 const place=/^https?:/.test(location.href)?location.href:location.ancestorOrigins?.[0]||'';
 try{info=JSON.parse(native.page(place)||'null')}catch(_){}
 if(!info)return;

 const refused=new WeakSet();
 function refuse(){const e=new ReferenceError('undefined');refused.add(e);throw e}
 addEventListener('error',e=>{if(e.error&&typeof e.error==='object'&&refused.has(e.error)){e.preventDefault();e.stopImmediatePropagation()}},true);
 const wrap=(owner,key,apply)=>{const f=owner&&owner[key];if(typeof f==='function')owner[key]=new Proxy(f,{apply})};
 const literal=s=>new RegExp(s.replace(/[.*+?^${}()|[\]\\]/g,'\\$&'));
 function expression(s){
  const m=/^\/(.+)\/([a-z]*)$/s.exec(s);
  if(m)try{return new RegExp(m[1],m[2])}catch(_){}
  return literal(s)
 }
 /** A test for text, from plain words, a /pattern/, or either with ! in front. */
 function wants(s=''){
  if(!s||s==='*')return ()=>true;
  const not=s[0]==='!',re=expression(not?s.slice(1):s);
  return text=>{re.lastIndex=0;return re.test(text)!==not}
 }
 function options(args){const o={};for(let i=0;i+1<args.length;i+=2)o[args[i]]=args[i+1];return o}
 /** A test for a request, from words such as "url:/ads method:POST". */
 function request(s=''){
  if(!s||s==='*')return ()=>true;
  const tests=s.split(/\s+/).map(part=>{const m=/^(url|method|mode|credentials|body|referrer|type):(.+)$/.exec(part);return m?[m[1],wants(m[2])]:['url',wants(part)]});
  return r=>tests.every(([key,ok])=>ok(String(r[key]??'')))
 }
 const describe=(input,init)=>{const r=input instanceof Request?input:null;return {url:r?r.url:String(input),method:(init?.method||r?.method||'GET').toUpperCase(),mode:init?.mode||r?.mode,credentials:init?.credentials||r?.credentials,body:typeof init?.body==='string'?init.body:''}};
 const matching=(args)=>{const o=options(args);return request(o.propsToMatch||(args.length===1?args[0]:''))};
 const done=f=>{if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',f,{once:true});else f()};

 // Stops at the last name in "a.b.c", waiting for the parts that a page has not made yet.
 function reach(chain,found,owner=window){
  const dot=chain.indexOf('.');
  if(dot<0){found(owner,chain);return}
  const key=chain.slice(0,dot),rest=chain.slice(dot+1);
  let value=owner[key];
  if(value&&(typeof value==='object'||typeof value==='function')){reach(rest,found,value);return}
  const old=Object.getOwnPropertyDescriptor(owner,key);
  if(old&&(!old.configurable||old.get&&!old.get.waits))return;
  if(old?.get?.waits){old.get.waits.push([rest,found]);return}
  const waits=[[rest,found]],get=()=>value;get.waits=waits;
  Object.defineProperty(owner,key,{configurable:true,enumerable:true,get,set(v){
   value=v;
   if(v&&(typeof v==='object'||typeof v==='function'))for(const [r,f] of waits)try{reach(r,f,v)}catch(_){}
  }})
 }
 const nothing=()=>{};
 function constant(s){
  const fixed={undefined:undefined,null:null,true:true,false:false,'':'',"''":'',noopFunc:nothing,trueFunc:()=>true,falseFunc:()=>false,throwFunc:()=>{throw ''},
   noopCallbackFunc:()=>nothing,noopPromiseResolve:()=>Promise.resolve(new Response()),noopPromiseReject:()=>Promise.reject(),yes:'yes',no:'no',on:'on',off:'off',NaN:NaN,Infinity:Infinity};
  if(Object.hasOwn(fixed,s))return [fixed[s]];
  if(s==='{}'||s==='emptyObj')return [{}];
  if(s==='[]'||s==='emptyArr')return [[]];
  if(/^-?\d+(\.\d+)?$/.test(s))return [+s];
  if(s?.startsWith('json:'))try{return [JSON.parse(s.slice(5))]}catch(_){}
  if(s?.startsWith('{')&&s.includes('"value"'))try{return [JSON.parse(s).value]}catch(_){}
  return null
 }
 // Paths such as "a.b.[].c". [] and * stand for every entry, and [-] removes the entry that has the rest.
 const holds=(o,parts)=>!parts.length||!!o&&typeof o==='object'&&(/^(\[\]|\{\}|\*)$/.test(parts[0])?Object.values(o).some(v=>holds(v,parts.slice(1))):parts[0] in o&&holds(o[parts[0]],parts.slice(1)));
 function cut(o,parts){
  if(!o||typeof o!=='object')return false;
  const key=parts[0],rest=parts.slice(1);
  if(key==='[-]'||key==='{-}'){
   let hit=false;
   for(const k of Object.keys(o).reverse())if(holds(o[k],rest)){if(Array.isArray(o))o.splice(k,1);else delete o[k];hit=true}
   return hit
  }
  if(/^(\[\]|\{\}|\*)$/.test(key)){
   let hit=false;
   for(const k of Object.keys(o))if(rest.length)hit=cut(o[k],rest)||hit;else{delete o[k];hit=true}
   return hit
  }
  if(!(key in o))return false;
  return rest.length?cut(o[key],rest):delete o[key]
 }
 function pruner(remove='',needed=''){
  const split=s=>s.split(/\s+/).filter(Boolean).map(p=>p.split('.')),out=split(remove),need=split(needed);
  return o=>{if(o&&typeof o==='object'&&need.every(p=>holds(o,p)))for(const p of out)cut(o,p);return o}
 }
 const pruned=clean=>text=>{try{const o=JSON.parse(text),before=JSON.stringify(o);clean(o);const after=JSON.stringify(o);return after===before?text:after}catch(_){return text}};
 /** Lets a helper rewrite what fetch receives. */
 function received(ok,change){
  wrap(window,'fetch',(f,self,args)=>{
   const reply=Reflect.apply(f,self,args);
   if(!ok(describe(...args)))return reply;
   return reply.then(r=>r.ok&&r.body?r.clone().text().then(text=>{
    const next=change(text);
    if(next===text)return r;
    const made=new Response(next,{status:r.status,statusText:r.statusText,headers:r.headers});
    for(const key of ['url','type','redirected'])Object.defineProperty(made,key,{value:r[key]});
    return made
   }).catch(()=>r):r)
  })
 }
 const opened=new WeakMap();
 let watching=false;
 function xhr(){
  if(watching)return;
  watching=true;
  wrap(XMLHttpRequest.prototype,'open',(f,self,args)=>{opened.set(self,{method:String(args[0]).toUpperCase(),url:String(args[1])});return Reflect.apply(f,self,args)})
 }
 /** The same for XMLHttpRequest. */
 function answered(ok,change){
  xhr();
  const text=s=>{const f=Object.getOwnPropertyDescriptor(XMLHttpRequest.prototype,s);let from=null,to=null;
   Object.defineProperty(XMLHttpRequest.prototype,s,{...f,get(){
    const v=f.get.call(this),r=opened.get(this);
    if(this.readyState!==4||!r||!ok(r)||v===null)return v;
    if(typeof v==='object'){if(this.responseType!=='json')return v;return JSON.parse(change(JSON.stringify(v)))}
    if(v!==from){from=v;to=change(v)}
    return to
   }})};
  text('responseText');text('response')
 }
 function nodes(name,pattern,act,extra={}){
  const kind=wants(name.toLowerCase()==='#text'?'/^#text$/i':name.startsWith('/')?name:'/^'+name+'$/i'),ok=wants(pattern),also=wants(extra.condition||extra.includes||''),not=extra.excludes?wants(extra.excludes):()=>false;
  let left=+extra.sedCount||Infinity;
  const look=n=>{
   if(left<=0||n===document.currentScript||!kind(n.nodeName))return;
   const text=n.textContent;
   if(!text||!ok(text)||!also(text)||not(text))return;
   left--;act(n,text)
  };
  const all=root=>{look(root);const w=document.createTreeWalker(root,NodeFilter.SHOW_ELEMENT|NodeFilter.SHOW_TEXT);while(w.nextNode())look(w.currentNode)};
  if(document.documentElement)all(document.documentElement);
  const watch=new MutationObserver(list=>{for(const m of list)for(const n of m.addedNodes)all(n);if(left<=0)watch.disconnect()});
  watch.observe(document,{childList:true,subtree:true});
  if(!extra.stay)addEventListener('load',()=>setTimeout(()=>watch.disconnect(),5000),{once:true})
 }
 // Script text can only be set through a policy on pages that ask for one.
 let policy=null;
 const words=(n,text)=>{
  if(n.nodeName==='SCRIPT'&&window.trustedTypes)try{policy=policy||trustedTypes.createPolicy('cove-'+Math.random().toString(36).slice(2),{createScript:s=>s});n.textContent=policy.createScript(text);return}catch(_){}
  n.textContent=text
 };
 const elements=(selector,act,wait='')=>{
  const go=()=>{try{document.querySelectorAll(selector).forEach(act)}catch(_){}};
  if(!/\bcomplete\b/.test(wait))done(go);
  if(document.readyState==='complete')go();else addEventListener('load',go,{once:true});
  if(/\bstay\b/.test(wait)||!wait)done(()=>{let due=0;new MutationObserver(()=>{if(!due)due=setTimeout(()=>{due=0;go()},150)}).observe(document.documentElement,{childList:true,subtree:true,attributes:true,attributeFilter:['class','disabled','style']})})
 };
 const timer=name=>(pattern='',delay='')=>{
  const ok=wants(pattern),not=delay[0]==='!',ms=not?delay.slice(1):delay;
  wrap(window,name,(f,self,args)=>{
   const right=!ms||(+(args[1]||0)===+ms)!==not;
   if((pattern||ms)&&right&&ok(typeof args[0]==='function'?Function.prototype.toString.call(args[0]):String(args[0])))args[0]=nothing;
   return Reflect.apply(f,self,args)
  })
 };
 const faster=name=>(pattern='',delay='1000',factor='0.05')=>{
  const ok=wants(pattern),by=Math.min(50,Math.max(.001,+factor||.05));
  wrap(window,name,(f,self,args)=>{
   if((delay==='*'||+(args[1]||0)===(+delay||1000))&&ok(typeof args[0]==='function'?Function.prototype.toString.call(args[0]):String(args[0])))args[1]*=by;
   return Reflect.apply(f,self,args)
  })
 };
 const store=name=>(key,value)=>{
  if(value==='$remove$'){const ok=wants(key);for(const k of Object.keys(window[name]))if(key[0]==='/'?ok(k):k===key)window[name].removeItem(k);return}
  if(/^(|undefined|null|true|false|yes|no|on|off|accept(ed)?|reject(ed)?|allow(ed)?|den(y|ied)|\{\}|\[\]|""|-?\d{1,5}|\$now\$)$/i.test(value||''))window[name].setItem(key,value==='$now$'?Date.now():value||'')
 };
 const abort=reading=>chain=>reach(chain,(owner,key)=>{
  const old=Object.getOwnPropertyDescriptor(owner,key);
  if(old&&!old.configurable)return;
  let value=owner[key];
  Object.defineProperty(owner,key,reading?{configurable:false,get:refuse,set:nothing}:{configurable:false,get:()=>value,set:refuse})
 });
 const guard=(chain,bad)=>reach(chain,(owner,key)=>{
  const old=Object.getOwnPropertyDescriptor(owner,key);
  if(old&&!old.configurable)return;
  let value=owner[key];
  Object.defineProperty(owner,key,{configurable:true,enumerable:true,
   get(){if(bad())refuse();return old?.get?old.get.call(this):value},
   set(v){if(bad())refuse();if(old?.set)old.set.call(this,v);else value=v}})
 });
 const helpers={
  set_constant(chain,given){
   const made=constant(given);
   if(!made)return;
   const [value]=made;
   reach(chain,(owner,key)=>{
    const old=Object.getOwnPropertyDescriptor(owner,key);
    if(old&&!old.configurable)return;
    const now=old&&'value' in old?old.value:undefined;
    if(now!=null&&value!=null&&typeof now!==typeof value)return;
    Object.defineProperty(owner,key,{configurable:false,enumerable:true,get:()=>value,set:nothing})
   })
  },
  abort_on_property_read:abort(true),
  abort_on_property_write:abort(false),
  abort_current_script(chain,pattern,source){
   const ok=wants(pattern),from=wants(source),self=document.currentScript;
   guard(chain,()=>{const s=document.currentScript;return s instanceof HTMLScriptElement&&s!==self&&(!source||from(s.src))&&ok(s.src&&!s.textContent?s.src:s.textContent)})
  },
  abort_on_stack_trace(chain,pattern){const ok=wants(pattern);guard(chain,()=>ok(new Error().stack||''))},
  prevent_window_open(pattern='',wait='',stand=''){
   if(pattern==='0'||pattern==='1'){pattern=wait?(pattern==='0'?'!':'')+wait:'';wait=''}
   const ok=wants(pattern);
   wrap(window,'open',(f,self,args)=>{
    if(!ok(args.join(' ')))return Reflect.apply(f,self,args);
    if(!stand&&!wait)return null;
    const other={closed:false,close(){this.closed=true},focus:nothing,blur:nothing,postMessage:nothing,location:{href:'about:blank',replace:nothing,assign:nothing},document:document.implementation.createHTMLDocument('')};
    return other
   })
  },
  prevent_timeout:timer('setTimeout'),
  prevent_interval:timer('setInterval'),
  prevent_frame:timer('requestAnimationFrame'),
  faster_interval:faster('setInterval'),
  faster_timeout:faster('setTimeout'),
  prevent_listener(type='',pattern=''){
   const kind=wants(type&&type[0]!=='/'&&type[0]!=='!'?'/^'+type.replace(/[.*+?^${}()|[\]\\]/g,'\\$&')+'$/':type),ok=wants(pattern);
   wrap(EventTarget.prototype,'addEventListener',(f,self,args)=>{
    const g=args[1],text=typeof g==='function'?Function.prototype.toString.call(g):typeof g?.handleEvent==='function'?Function.prototype.toString.call(g.handleEvent):'';
    if((type||pattern)&&g&&kind(String(args[0]))&&ok(text))return;
    return Reflect.apply(f,self,args)
   })
  },
  prevent_fetch(match,body=''){
   const ok=request(match),text={'':'',emptyObj:'{}',emptyArr:'[]',true:'true',false:'false'}[body]??'';
   wrap(window,'fetch',(f,self,args)=>{
    const r=describe(...args);
    if(!ok(r))return Reflect.apply(f,self,args);
    const made=new Response(text,{status:200,headers:{'content-type':'text/plain'}});
    Object.defineProperty(made,'url',{value:r.url});return Promise.resolve(made)
   })
  },
  prevent_xhr(match,body=''){
   xhr();
   const ok=request(match),text={'':'',emptyObj:'{}',emptyArr:'[]',true:'true',false:'false'}[body]??'';
   wrap(XMLHttpRequest.prototype,'send',(f,self,args)=>{
    const r=opened.get(self);
    if(!r||!ok(r))return Reflect.apply(f,self,args);
    const kind=self.responseType,value=kind==='json'?JSON.parse(text||'{}'):kind==='arraybuffer'?new ArrayBuffer(0):kind==='blob'?new Blob([]):kind==='document'?document.implementation.createHTMLDocument(''):text;
    for(const [k,v] of Object.entries({readyState:4,status:200,statusText:'OK',response:value,responseText:text,responseURL:r.url}))Object.defineProperty(self,k,{value:v,configurable:true});
    setTimeout(()=>{for(const type of ['readystatechange','load','loadend'])self.dispatchEvent(type==='readystatechange'?new Event(type):new ProgressEvent(type))},1)
   })
  },
  no_eval_if(pattern){const ok=wants(pattern);wrap(window,'eval',(f,self,args)=>ok(String(args[0]))?undefined:Reflect.apply(f,self,args))},
  no_eval(){window.eval=new Proxy(window.eval,{apply:nothing})},
  no_webrtc(){for(const k of ['RTCPeerConnection','webkitRTCPeerConnection'])if(window[k])window[k]=function(){return {close:nothing,createDataChannel:nothing,createOffer:nothing,setRemoteDescription:nothing,addEventListener:nothing}}},
  json_prune(remove,needed){
   const clean=pruner(remove,needed);
   wrap(JSON,'parse',(f,self,args)=>clean(Reflect.apply(f,self,args)));
   wrap(Response.prototype,'json',(f,self,args)=>Reflect.apply(f,self,args).then(clean))
  },
  json_prune_fetch(remove,needed,...rest){received(matching(rest),pruned(pruner(remove,needed)))},
  json_prune_xhr(remove,needed,...rest){answered(matching(rest),pruned(pruner(remove,needed)))},
  replace_fetch(pattern,to='',match=''){const re=pattern==='*'?/^[\s\S]*$/:expression(pattern);received(request(match),s=>s.replace(re,to))},
  replace_xhr(pattern,to='',match=''){const re=pattern==='*'?/^[\s\S]*$/:expression(pattern);answered(request(match),s=>s.replace(re,to))},
  remove_node_text(name,pattern,...rest){nodes(name,pattern,n=>words(n,''),options(rest))},
  replace_node_text(name,pattern,to='',...rest){const re=expression(pattern);nodes(name,pattern,(n,text)=>words(n,text.replace(re,to)),options(rest))},
  remove_attr(names,selector='',wait=''){const list=names.split(/\s*\|\s*/);elements(selector||list.map(n=>'['+n+']').join(),el=>list.forEach(n=>{if(el.hasAttribute(n))el.removeAttribute(n)}),wait)},
  remove_class(names,selector='',wait=''){const list=names.split(/\s*\|\s*/);elements(selector||list.map(n=>'.'+CSS.escape(n)).join(),el=>{if(list.some(n=>el.classList.contains(n)))el.classList.remove(...list)},wait)},
  set_attr(selector,name,value=''){if(/^(|true|false|\d{1,5}|\[.+\])$/.test(value)&&!/^on/i.test(name))elements(selector,el=>{const v=value[0]==='['?el.getAttribute(value.slice(1,-1))||'':value;if(el.getAttribute(name)!==v)el.setAttribute(name,v)})},
  set_local:store('localStorage'),
  set_session:store('sessionStorage'),
  set_cookie(name,value,path='/'){if(/^(true|false|yes|no|y|n|on|off|ok|accept(ed)?|reject(ed)?|allow(ed)?|den(y|ied)|necessary|required|essential|hide|hidden|closed?|dismiss(ed)?|\d{1,5})$/i.test(value||'')&&!document.cookie.split('; ').some(c=>c===name+'='+value))document.cookie=encodeURIComponent(name)+'='+value+(path==='none'?'':'; path=/')},
  remove_cookie(pattern){
   const ok=wants(pattern),go=()=>{for(const c of document.cookie.split(';')){
    const name=c.split('=')[0].trim();
    if(!name||!ok(name))continue;
    const parts=location.hostname.split('.');
    for(const where of ['',...parts.map((_,i)=>'; domain=.'+parts.slice(i).join('.'))])document.cookie=name+'=; path=/; max-age=0'+where
   }};
   go();addEventListener('beforeunload',go)
  },
  popads_dummy(){for(const k of ['PopAds','popns'])try{Object.defineProperty(window,k,{value:{}})}catch(_){}}
 };
 for(const [name,args] of info.run)if(Object.hasOwn(helpers,name))try{helpers[name](...args)}catch(_){}

 // Style sheets made here are not subject to the page's own content policy.
 const sheets=[];
 function style(css){
  if(!css)return;
  const s=new CSSStyleSheet();s.replaceSync(css);sheets.push(s);wear()
 }
 function wear(){
  const worn=document.adoptedStyleSheets,missing=sheets.filter(s=>!worn.includes(s));
  if(missing.length)document.adoptedStyleSheets=[...worn,...missing]
 }
 style(info.css);

 const steps={
  'css-selector':(list,s,first)=>first?[...document.querySelectorAll(s)]:list.flatMap(n=>{
   // " .a" and "> .a" continue from the element. ".a" narrows it.
   if(/^\s|^[>+~]/.test(s))return [...n.querySelectorAll(/^\s*[>+~]/.test(s)?':scope '+s:s)];
   return n.matches(s)?[n]:[]
  }),
  'has-text':(list,s)=>{const ok=wants(s);return list.filter(n=>ok(n.textContent||''))},
  'min-text-length':(list,s)=>list.filter(n=>(n.textContent||'').length>=+s),
  'matches-path':(list,s)=>wants(s)(location.pathname+location.search)?list:[],
  'matches-attr':(list,s)=>{const m=/^("?)(.+?)\1(?:=("?)(.+?)\3)?$/s.exec(s);if(!m)return [];const name=wants(m[2][0]==='/'?m[2]:'/^'+m[2]+'$/'),value=wants(m[4]||'');return list.filter(n=>[...n.attributes].some(a=>name(a.name)&&value(a.value)))},
  upward:(list,s)=>list.map(n=>{if(!/^\d+$/.test(s))return n.parentElement?.closest(s);for(let i=+s;i>0&&n;i--)n=n.parentElement;return n}).filter(Boolean),
  xpath:(list,s)=>list.flatMap(n=>{const r=document.evaluate(s,n,null,XPathResult.ORDERED_NODE_SNAPSHOT_TYPE,null);return Array.from({length:r.snapshotLength},(_,i)=>r.snapshotItem(i)).filter(x=>x instanceof Element)})
 };
 for(const [name,pseudo] of [['matches-css',null],['matches-css-before','::before'],['matches-css-after','::after']])
  steps[name]=(list,s)=>{const at=s.indexOf(':'),key=s.slice(0,at).trim(),ok=wants(s.slice(at+1).trim().replace(/^([^/].*)$/,m=>'/^'+m.replace(/[.*+?^${}()|[\]\\]/g,'\\$&')+'$/'));return list.filter(n=>ok(getComputedStyle(n,pseudo).getPropertyValue(key)))};
 function act(el,action){
  const arg=action?.arg;
  switch(action?.type){
   case 'remove':el.remove();break;
   case 'style':for(const part of arg.split(';')){const at=part.indexOf(':');if(at>0)el.style.setProperty(part.slice(0,at).trim(),part.slice(at+1).replace(/!\s*important/,'').trim(),'important')}break;
   case 'remove-attr':for(const a of [...el.attributes])if(wants(arg[0]==='/'?arg:'/^'+arg+'$/')(a.name))el.removeAttribute(a.name);break;
   case 'remove-class':el.classList.remove(arg);break;
   default:el.style.setProperty('display','none','important')
  }
 }
 function apply(){
  for(const rule of info.rules)try{
   let list=[document.documentElement];
   rule.selector.forEach((step,i)=>{const f=steps[step.type];if(!f)throw 0;if(list.length)list=f(list,step.arg,!i)});
   for(const el of new Set(list))act(el,rule.action)
  }catch(_){}
 }
 const seen=new Set();
 let fresh=[],due=0;
 function collect(root){
  const each=el=>{
   if(el.id&&!seen.has('#'+el.id)){seen.add('#'+el.id);fresh.push('#'+el.id)}
   for(const c of el.classList)if(!seen.has('.'+c)){seen.add('.'+c);fresh.push('.'+c)}
  };
  if(root instanceof Element)each(root);
  for(const el of root.querySelectorAll('[id],[class]'))each(el)
 }
 function settle(){
  due=0;wear();
  if(info.generic&&fresh.length){
   const list=fresh;fresh=[];
   style(native.named(JSON.stringify({classes:list.filter(s=>s[0]==='.').map(s=>s.slice(1)),ids:list.filter(s=>s[0]==='#').map(s=>s.slice(1)),except:info.except})))
  }
  if(info.rules.length)apply()
 }
 if(info.generic||info.rules.length){
  const watch=new MutationObserver(list=>{
   // A video on the whole screen covers everything these rules could hide.
   if(info.generic)for(const m of list)for(const n of m.addedNodes)if(n instanceof Element)collect(n);
   if(!due&&!document.fullscreenElement)due=setTimeout(settle,document.readyState==='loading'?40:200)
  });
  watch.observe(document,{childList:true,subtree:true});
  done(()=>{if(info.generic)collect(document);settle()})
 }
})();
