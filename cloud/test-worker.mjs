// Offline OAuth route/diagnostics test. The Worker source is evaluated with
// Cloudflare's runtime imports replaced by test stubs; never call real Google.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const source=fs.readFileSync(new URL('./worker.mjs',import.meta.url),'utf8')
 .replace(/^import .*;$/gm,'').replace('export default','globalThis.worker=').replace('export class Room','class Room');
const base='https://cove-sync.the-lineup.workers.dev';
const env={GOOGLE_CLIENT_ID:'12345-example.apps.googleusercontent.com',GOOGLE_CLIENT_SECRET:'example-secret',SESSION_KEY:Buffer.alloc(32,12).toString('base64')};
const scope='openid https://www.googleapis.com/auth/drive.appdata';
let nonce,challenge,mode='ok',pair=null;
env.ROOMS={idFromName:x=>x,get:()=>({
 putTicket:async p=>{if(mode==='store')throw Error('private-exception');pair=p},
 claim:async()=>{const p=pair;pair=null;return p}
})};
const sandbox=vm.createContext({crypto,TextEncoder,TextDecoder,URL,URLSearchParams,Response,Request,btoa,atob,DurableObject:class {},
 fetch:async(url,{body})=>{
  assert.equal(url,'https://oauth2.googleapis.com/token');
  assert.equal(body.get('grant_type'),'authorization_code');
  const actual=Buffer.from(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(body.get('code_verifier')))).toString('base64url');
  assert.equal(actual,challenge);
  if(mode==='client')return Response.json({error:'invalid_client',error_description:'private-exception'},{status:401});
  if(mode==='grant')return Response.json({error:'invalid_grant'},{status:400});
  const payload=Buffer.from(JSON.stringify({aud:env.GOOGLE_CLIENT_ID,iss:'https://accounts.google.com',sub:'private-owner',exp:Date.now()/1000+600,nonce:mode==='nonce'?'invalid':nonce})).toString('base64url');
  return Response.json({refresh_token:mode==='refresh'?undefined:'private-refresh',id_token:'x.'+payload+'.x',scope:mode==='scope'?'openid':scope})
 }});
vm.runInContext(source,sandbox);
const worker=sandbox.worker;
const get=(path,headers={})=>worker.fetch(new Request(base+path,{headers}),env);
async function start(){
 const r=await get('/start');assert.equal(r.status,302);
 const g=new URL(r.headers.get('location'));nonce=g.searchParams.get('nonce');challenge=g.searchParams.get('code_challenge');
 return {state:g.searchParams.get('state'),cookie:r.headers.get('set-cookie').split(';')[0]}
}
async function callback(kind){
 mode=kind;
 const {state,cookie}=await start();
 return get('/callback?state='+state+'&code=private-code',{cookie})
}
async function expectCode(r,code){
 assert.equal(r.status,503);
 const text=await r.text();
 assert(text.includes(code));assert(!text.includes('private-'));assert(!text.includes(env.GOOGLE_CLIENT_SECRET));assert(!text.includes(env.SESSION_KEY))
}
const saved=env.SESSION_KEY;env.SESSION_KEY='bad-key';
await expectCode(await get('/start'),'COVE-SESSION-KEY');env.SESSION_KEY=saved;
for(const [kind,code] of [['client','COVE-CLIENT-SECRET'],['grant','COVE-GOOGLE-GRANT'],['refresh','COVE-GOOGLE-REFRESH'],['scope','COVE-GOOGLE-SCOPE'],['nonce','COVE-GOOGLE-IDENTITY'],['store','COVE-PAIRING-STORE']])await expectCode(await callback(kind),code);
const r=await callback('ok');assert.equal(r.status,200);
const result=(await r.text()).match(/the-lineup\.([A-Z2-9]{12})/);assert(result);
const claim=()=>worker.fetch(new Request(base+'/claim',{method:'POST',headers:{'content-type':'application/json'},body:JSON.stringify({code:result[1]})}),env);
const response=await claim();assert.equal(response.status,200);const t=await response.json();assert.equal(t.owner.length,43);assert(!t.ticket.includes('private-refresh'));assert.equal((await claim()).status,400);
console.log('Worker preflight, safe OAuth diagnostics, valid callback and single-use pairing passed');
