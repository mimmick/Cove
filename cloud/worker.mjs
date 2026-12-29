// A separate Worker, independent of cove-codes. No permanent database of saves or accounts.
import '../android-test/app/src/main/assets/save-format.js';
const enc=new TextEncoder(),dec=new TextDecoder();
const random=n=>crypto.getRandomValues(new Uint8Array(n));
const encode=b=>btoa(Array.from(new Uint8Array(b),v=>String.fromCharCode(v)).join('')).replaceAll('+','-').replaceAll('/','_').replace(/=+$/,'');
const decode=s=>Uint8Array.from(atob(s.replaceAll('-','+').replaceAll('_','/')),c=>c.charCodeAt(0));
const headers={'cache-control':'no-store','referrer-policy':'no-referrer','x-content-type-options':'nosniff',
 'content-security-policy':"default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'"};
const reply=(body,status=200)=>Response.json(body,{status,headers});
const problem=(error,status=400)=>reply({error},status);
function screen(title,message){
 return new Response(`<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><title>Cove · Drive</title>
 <style>body{background:#240642;color:white;font:18px/1.6 system-ui;margin:12vh auto;max-width:32em;padding:2em}strong{font-size:2em;letter-spacing:.1em}a{background:white;color:#360665;padding:.7em 1em;border-radius:1em;display:inline-block}small{color:#d5c0eb}</style>
 <b>Cove &nbsp; / &nbsp; My List</b><h1>${title}</h1>${message}`,{headers:{...headers,'content-type':'text/html; charset=utf-8'}})
}
async function sessionKey(env){
 const bytes=decode(env.SESSION_KEY);
 if(bytes.length!==32)throw Error('Key configuration');
 return crypto.subtle.importKey('raw',bytes,'AES-GCM',false,['encrypt','decrypt'])
}
async function seal(env,value){
 const iv=random(12);
 const box=await crypto.subtle.encrypt({name:'AES-GCM',iv},await sessionKey(env),enc.encode(JSON.stringify(value)));
 return encode(iv)+'.'+encode(box)
}
async function unseal(env,input){
 const [iv,box]=input.split('.');
 return JSON.parse(dec.decode(await crypto.subtle.decrypt({name:'AES-GCM',iv:decode(iv)},await sessionKey(env),decode(box))))
}
async function google(env,fields){
 const body=new URLSearchParams({client_id:env.GOOGLE_CLIENT_ID,client_secret:env.GOOGLE_CLIENT_SECRET,...fields});
 const r=await fetch('https://oauth2.googleapis.com/token',{method:'POST',body,redirect:'error'});
 if(!r.ok)throw Error(r.status===400?'reconnect':'Google');
 return r.json()
}
function room(env,id){return env.ROOMS.get(env.ROOMS.idFromName(id))}
const MAX=3000000;
async function jsonBody(request){
 const reader=request.body?.getReader();if(!reader)throw Error('Missing body');
 const chunks=[];let size=0;
 try{for(;;){const {done,value}=await reader.read();if(done)break;size+=value.length;
  if(size>MAX)throw Error('Too large');chunks.push(value)
 }}finally{await reader.cancel().catch(()=>{})}
 const bytes=new Uint8Array(size);let at=0;for(const chunk of chunks){bytes.set(chunk,at);at+=chunk.length}
 return JSON.parse(dec.decode(bytes))
}
export default {
 async fetch(request,env){
  const u=new URL(request.url);
  try {
   if(u.protocol!=='https:'||!/^cove-sync\.[a-z0-9-]+\.workers\.dev$/.test(u.hostname))return problem('Invalid host');
   if(request.method==='GET'&&u.pathname==='/')return screen('Connect Google Drive',
    '<p>Sync Cove profiles and My List across your own devices. Cove uses its private Google Drive folder. Cloudflare processes the sync in transit.</p><p><a href="/start">Continue with Google</a></p><small>Only enter your code on a device you trust. Never send it to anyone.</small>');
   const redirect_uri=u.origin+'/callback';
   if(request.method==='GET'&&u.pathname==='/start'){
    const state=encode(random(32)),verifier=encode(random(32)),nonce=encode(random(32));
    const challenge=encode(await crypto.subtle.digest('SHA-256',enc.encode(verifier)));
    const args=new URLSearchParams({response_type:'code',client_id:env.GOOGLE_CLIENT_ID,redirect_uri,
      scope:'openid https://www.googleapis.com/auth/drive.appdata',state,nonce,code_challenge:challenge,code_challenge_method:'S256',access_type:'offline',prompt:'select_account consent'});
    return new Response(null,{status:302,headers:{...headers,location:'https://accounts.google.com/o/oauth2/v2/auth?'+args,
      'set-cookie':'__Host-cove='+state+'.'+verifier+'.'+nonce+'; Secure; HttpOnly; SameSite=Lax; Path=/; Max-Age=600'}})
   }
   if(request.method==='GET'&&u.pathname==='/callback'){
    const state=u.searchParams.get('state');
    const cookie=(request.headers.get('cookie')||'').split(/; */).find(v=>v.startsWith('__Host-cove='))?.slice(12).split('.');
    if(!state||!u.searchParams.get('code')||cookie?.length!==3||cookie[0]!==state)return screen('Sign-in cancelled','<a href="/">Try again</a>');
    const token=await google(env,{grant_type:'authorization_code',code:u.searchParams.get('code'),code_verifier:cookie[1],redirect_uri});
    // The ID token is received directly from Google's HTTPS token endpoint.
    const claims=JSON.parse(dec.decode(decode(token.id_token.split('.')[1])));
    if(typeof token.refresh_token!=='string'||claims.nonce!==cookie[2]||!token.scope?.split(' ').includes('https://www.googleapis.com/auth/drive.appdata')||claims.aud!==env.GOOGLE_CLIENT_ID||!claims.sub||!['accounts.google.com','https://accounts.google.com'].includes(claims.iss)||!(claims.exp>Date.now()/1000))throw Error('Login');
    const owner=encode(await crypto.subtle.digest('SHA-256',enc.encode('cove:'+claims.sub)));
    const ticket=await seal(env,{owner,refresh:token.refresh_token});
    const code=Array.from(random(12),v=>'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'[v%32]).join('');
    await room(env,'pair:'+code).putTicket({ticket,owner,expiry:Date.now()+300000});
    return screen('Link your device','<p>In Cove open Settings → Profiles → Connect Google Drive. Enter the full code within five minutes.</p><strong style="overflow-wrap:anywhere">'+u.hostname.split('.')[1]+'.'+code+'</strong><p>Use a different code for each device. Close this page after pairing.</p>')
   }
   if(request.method!=='POST'||!request.headers.get('content-type')?.startsWith('application/json'))return problem('Invalid request');
   if(+request.headers.get('content-length')>MAX)return problem('Save too large');
   const body=await jsonBody(request);
   if(u.pathname==='/claim'&&/^[A-Z2-9]{12}$/.test(body.code)){
    const pair=await room(env,'pair:'+body.code).claim();
    return pair?reply(pair):problem('Code expired or already used. Get a new code.')
   }
   if(u.pathname!=='/sync')return problem('Unknown operation');
   let session;
   try{const auth=request.headers.get('authorization');if(!auth?.startsWith('Bearer ')||auth.length>4096)throw Error();session=await unseal(env,auth.slice(7));if(!/^[A-Za-z0-9_-]{43}$/.test(session.owner)||typeof session.refresh!=='string')throw Error()}catch{return problem('Reconnect Google Drive.',401)}
   if(body.owner!==session.owner)return problem('Wrong Google account.',403);
   const data=globalThis.CoveSave.clean(body.save);
   const result=await room(env,'drive:'+session.owner).sync(session.refresh,data);
   return reply(result)
  }catch(e){return problem(e.message==='reconnect'?'Reconnect Google Drive.':'Sync failed. Local saves are safe.',503)}
 }
};

import {DurableObject} from 'cloudflare:workers';
import {syncDrive} from './drive.mjs';
export class Room extends DurableObject {
 queue=Promise.resolve();
 async putTicket(pair){
  await this.ctx.storage.setAlarm(pair.expiry);
  await this.ctx.storage.put('ticket',pair)
 }
 async alarm(){await this.ctx.storage.deleteAll()}
 async claim(){
  return this.ctx.storage.transaction(async store=>{
   const pair=await store.get('ticket');
   if(!pair||pair.expiry<Date.now())return null;
   await store.delete('ticket');
   return pair
  })
 }
 async sync(refresh,save){
  const work=this.queue.then(async()=>{
   const token=await google(this.env,{grant_type:'refresh_token',refresh_token:refresh});
   if(typeof token.access_token!=='string')throw Error('Google');
   return syncDrive(token.access_token,save)
  });
  this.queue=work.then(()=>{},()=>{});
  return work
 }
}
