// Render the actual header markup in Edge at several device scale factors.
// The site behind the toolbar and the animated TV backdrop are omitted.
import {chromium} from 'playwright-core';
import fs from 'node:fs';
import path from 'node:path';
const tv=fs.readFileSync('../android-test/app/src/main/assets/index.html','utf8');
const header=tv.match(/<header>.*?<\/header>/s)[0].replace('<div id="clock"></div>','<div id="clock">10:15 AM</div>');
const style=[...tv.matchAll(/<style[^>]*>(.*?)<\/style>/gs)].map(m=>m[1]).join('').replaceAll('Roboto,Arial,sans-serif','"Segoe UI",Roboto,Arial,sans-serif');
const edge=await chromium.launch({channel:'msedge'});
try {
 for(const scale of [1,1.5,2]){
  const p=await edge.newPage({viewport:{width:1200,height:675},deviceScaleFactor:scale});
  await p.addInitScript(()=>{window.chrome??={};window.chrome.webview={hostObjects:{sync:{cove:{ask:()=>'{}'}}}}});
  await p.route('https://cove.invalid/**',route=>{
   const name=new URL(route.request().url()).pathname.slice(1);
   if(!['bar.html','bar.js','ask.js','bar.css','cove.css'].includes(name))return route.abort();
   return route.fulfill({path:path.resolve(name==='cove.css'?'ui/cove.css':'ui/player/'+name)});
  });
  await p.goto('https://cove.invalid/bar.html');
  await p.evaluate(()=>paint({tracked:true,season:12,episode:15,duration:5400,position:100,rate:0,blocker:'On',edit:'https://example.com'}));
  for(const width of [1200,1000,900,701,640,530,427,320]){
   await p.setViewportSize({width,height:400});
   const ok=await p.evaluate(()=>bar.scrollWidth<=innerWidth&&bar.offsetHeight===58&&[...bar.querySelectorAll('button,input')].filter(x=>x.offsetWidth).every(x=>x.getBoundingClientRect().right<=innerWidth)&&['back','home','address','full','menu'].every(id=>$(id).offsetWidth>0));
   if(!ok)throw Error('Toolbar overflow at '+width+' scale '+scale);
  }
  await p.setViewportSize({width:1200,height:675});
  const player=await p.locator('#bar').screenshot();
  await p.setContent('<style>'+fs.readFileSync('ui/cove.css','utf8')+style+'body{background:#260345;color:white}</style>'+header);
  const home=await p.screenshot({clip:{x:0,y:0,width:1200,height:106}});
  await p.setViewportSize({width:2400,height:110});
  await p.setContent('<body style="display:flex;margin:0;background:#260345;align-items:center">'+[home,player].map(b=>'<img width="1200" src="data:image/png;base64,'+b.toString('base64')+'">').join(''));
  await p.screenshot({path:'target/shots/headers-'+scale*100+'.png'});
  await p.close();
 }
} finally { await edge.close() }
