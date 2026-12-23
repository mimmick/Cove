// Stored with the existing launcher preferences. Economy overrides are reversible.
const dashFields=[
 ['Performance','eco',['Normal','Economy']],
 ['Clock','time',['12 hour','24 hour','Hidden']],
 ['Date','date',['Off','Month & day','Weekday']],
 ['Tile spacing','gap',['Standard','Compact','Close']],
 ['Focus ring','ring',['Normal','Thin','Bold']],
 ['Long press','hold',['550 ms','350 ms','800 ms']],
 ['Mouse focus','hover',['Hover','Click only']],
 ['Wheel speed','wheel',['Normal','Fast','Slow']],
 ['Sidebar ends','ends',['Wrap','Stop']],
 ['Restore defaults','reset'],['Save changes','save']
];
const dash={};
for(const [,key,opts] of dashFields)if(opts)dash[key]=opts[prefs.dash?.[key]]?Number(prefs.dash[key]):0;
let clockTimer,clockVisible=true;
const dates=[null,{month:'short',day:'numeric'},{weekday:'long'}];
function clock(){
 clearTimeout(clockTimer);
 if(document.hidden||!clockVisible)return;
 const now=new Date(),node=$('#clock');
 const time=dash.time===2?'':dash.time===1?now.toTimeString().slice(0,5):(now.getHours()%12||12)+':'+String(now.getMinutes()).padStart(2,'0')+(now.getHours()<12?' am':' pm');
 const date=dash.date?now.toLocaleDateString('en-US',dates[dash.date]):'';
 if(node.clockKey!==time+'|'+date){
  node.clockKey=time+'|'+date;node.textContent=time;if(date)el(node,'stamp',date)
 }
 if(time)clockTimer=setTimeout(clock,60040-Date.now()%60000);
 else if(dash.date)clockTimer=setTimeout(clock,new Date(now.getFullYear(),now.getMonth(),now.getDate()+1)-now+50)
}
document.addEventListener('visibilitychange',clock);
function nextSection(step){
 const index=navOrder.indexOf(tab)+step;
 return navOrder[dash.ends?Math.max(0,Math.min(index,navOrder.length-1)):(index+navOrder.length)%navOrder.length]
}
function applyDash(){
 document.body.dataset.gap=dash.gap;
 document.body.classList.toggle('economy',!!dash.eco);
 clock()
}
applyDash()
