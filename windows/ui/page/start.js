// Runs before a web page's own scripts, in every page and frame. The names of Cove's two connections are random for each start.
(()=>{
const view=window.chrome?.webview;
if(!view?.hostObjects||!/^(https?:|about:|blob:|data:)/.test(location.protocol))return;
const [SHIELD,LINE]=['cove-shield','cove-line'];
{
 const ask=(name,text)=>{try{return String(view.hostObjects.sync['{host}'].ask(name,String(text)))}catch(_){return ''}};
 const post=view.postMessage.bind(view),way={postMessage:text=>post('{secret}'+text),onmessage:null};
 view.addEventListener('message',e=>{if(typeof e.data==='string')way.onmessage?.({data:e.data})});
 window[SHIELD]={page:url=>ask('page',url),named:query=>ask('named',query)};
 window[LINE]=way
}
