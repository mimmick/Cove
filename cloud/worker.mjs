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
function screen(title,message,status=200){
 return new Response(`<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><title>Cove · Drive</title>
 <style>body{background:#240642;color:white;font:18px/1.6 system-ui;margin:12vh auto;max-width:32em;padding:2em}strong{font-size:2em;letter-spacing:.1em}a{background:white;color:#360665;padding:.7em 1em;border-radius:1em;display:inline-block}small{color:#d5c0eb}</style>
 <b>Cove &nbsp; / &nbsp; My List</b><h1>${title}</h1>${message}`,{status,headers:{...headers,'content-type':'text/html; charset=utf-8'}})
}
// Fixed, non-secret diagnostics. Never echo Google response bodies, tokens,
 // callback URLs, cookies, account identifiers, or raw exception messages.
const failures={
 'COVE-CLIENT-ID':'Set GOOGLE_CLIENT_ID to the full Google Web application client ID.',
 'COVE-CLIENT-SECRET':'Check GOOGLE_CLIENT_SECRET in Cloudflare. It must match the Google Web application client.',
 'COVE-SESSION-KEY':'Set SESSION_KEY to the base64 encoding of 32 random bytes. Keep that value safely backed up.',
 'COVE-GOOGLE-GRANT':'Google did not accept the authorization grant. Start sign-in again; check the client and redirect URI if it keeps failing.',
 'COVE-GOOGLE-CONFIG':'Google rejected the OAuth configuration. Check the client, consent screen, and authorized callback URI.',
 'COVE-GOOGLE-EXCHANGE':'Google token exchange is unavailable. Try again later.',
 'COVE-GOOGLE-REFRESH':'Google did not return a refresh token. Revoke Cove access in your Google account, then sign in again.',
 'COVE-GOOGLE-SCOPE':'Google did not grant Cove application-data access. Approve that permission when signing in.',
 'COVE-GOOGLE-IDENTITY':'The Google identity response could not be validated. Start a fresh sign-in.',
 'COVE-PAIRING-STORE':'The pairing store is unavailable. Check the ROOMS Durable Object binding and deploy with the repository wrangler.toml.',
 'COVE-DRIVE':'Google Drive sync is unavailable. Local saves are safe.',
 'COVE-DRIVE-API-DISABLED':'Enable Google Drive API in the existing Cove Google Cloud project.',
 'COVE-DRIVE-NETWORK':'Google Drive request could not be sent.',
 'COVE-DRIVE-QUOTA':'Google Drive quota is temporarily exhausted.',
 'COVE-DRIVE-PERMISSION':'Google Drive rejected the requested permissions.',
 'COVE-DRIVE-SCOPE':'Google Drive application-data permission is missing.',
 'COVE-DRIVE-STORAGE':'Google Drive storage quota is exhausted.',
 'COVE-DRIVE-POLICY':'Google account or organization policy blocks Drive access.',
 'COVE-DRIVE-FILE-PERMISSION':'Google Drive denied access to the app-specific file.',
 'COVE-DRIVE-ACCOUNT':'Google account status prevents Drive access.',
 'COVE-DRIVE-403-NONJSON':'Google Drive returned a non-API forbidden response.',
 'COVE-DRIVE-403-LIST':'Google Drive refused to list app-specific files.',
 'COVE-DRIVE-403-READ':'Google Drive refused to read the app-specific save.',
 'COVE-DRIVE-403-CREATE':'Google Drive refused to create the app-specific save.',
 'COVE-DRIVE-403-UPDATE':'Google Drive refused to update the app-specific save.',
 'COVE-DRIVE-REQUEST':'Google Drive rejected the request format.',
 'COVE-DRIVE-UPSTREAM':'Google Drive returned an unexpected error.',
 'COVE-DRIVE-RESPONSE':'Google Drive returned an unreadable response.',
 'COVE-DRIVE-DUPLICATE':'Multiple or ambiguous cloud saves found; no save overwritten.',
 'COVE-DRIVE-SAVE':'Cloud save format could not be merged safely.',
 'COVE-DRIVE-SIZE':'Merged save exceeds the safe size limit.',
 'COVE-LOCAL-SAVE':'Local save format could not be validated.',
 'COVE-DRIVE-RPC':'Cloud save coordinator is unavailable.'
};
class FlowError extends Error {constructor(code){super(code);this.code=code}}
function fail(code){throw new FlowError(code)}
async function sessionKey(env){
 try{
  const bytes=decode(env.SESSION_KEY);
  if(bytes.length!==32)fail('COVE-SESSION-KEY');
  return await crypto.subtle.importKey('raw',bytes,'AES-GCM',false,['encrypt','decrypt'])
 }catch{fail('COVE-SESSION-KEY')}
}
async function ready(env){
 if(typeof env.GOOGLE_CLIENT_ID!=='string'||!/^\d+-[A-Za-z0-9_-]+\.apps\.googleusercontent\.com$/.test(env.GOOGLE_CLIENT_ID))fail('COVE-CLIENT-ID');
 if(typeof env.GOOGLE_CLIENT_SECRET!=='string'||env.GOOGLE_CLIENT_SECRET.trim().length<10)fail('COVE-CLIENT-SECRET');
 await sessionKey(env);
 if(!env.ROOMS||typeof env.ROOMS.idFromName!=='function'||typeof env.ROOMS.get!=='function')fail('COVE-PAIRING-STORE')
}
function signInProblem(code){
 const message=failures[code]||failures['COVE-GOOGLE-EXCHANGE'];
 return screen('Could not connect Google Drive','<p>'+message+'</p><p><small>Diagnostic: '+code+'</small></p><p><a href="/">Start a new sign-in</a></p>',503)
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
 let r;
 try{r=await fetch('https://oauth2.googleapis.com/token',{method:'POST',body,redirect:'error'})}
 catch{fail('COVE-GOOGLE-EXCHANGE')}
 if(!r.ok){
  const error=(await r.json().catch(()=>({}))).error;
  if(error==='invalid_client'||r.status===401)fail('COVE-CLIENT-SECRET');
  if(error==='invalid_grant')fail('COVE-GOOGLE-GRANT');
  if(['redirect_uri_mismatch','unauthorized_client','invalid_scope'].includes(error))fail('COVE-GOOGLE-CONFIG');
  fail('COVE-GOOGLE-EXCHANGE')
 }
 try{return await r.json()}catch{fail('COVE-GOOGLE-EXCHANGE')}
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
  let stage='COVE-DRIVE';
  const login=request.method==='GET'&&['/start','/callback'].includes(u.pathname);
  try {
   if(u.protocol!=='https:'||!/^cove-sync\.[a-z0-9-]+\.workers\.dev$/.test(u.hostname))return problem('Invalid host');
   if(request.method==='GET'&&u.pathname==='/')return screen('Connect Google Drive',
    '<p>Sync Cove profiles and My List across your own devices. Cove uses its private Google Drive folder. Cloudflare processes the sync in transit.</p><p><a href="/start">Continue with Google</a></p><small>Only enter your code on a device you trust. Never send it to anyone.</small>');
   const redirect_uri=u.origin+'/callback';
   if(request.method==='GET'&&u.pathname==='/start'){
    stage='COVE-GOOGLE-EXCHANGE';await ready(env);
    const state=encode(random(32)),verifier=encode(random(32)),nonce=encode(random(32));
    const challenge=encode(await crypto.subtle.digest('SHA-256',enc.encode(verifier)));
    const args=new URLSearchParams({response_type:'code',client_id:env.GOOGLE_CLIENT_ID,redirect_uri,
      scope:'openid https://www.googleapis.com/auth/drive.appdata',state,nonce,code_challenge:challenge,code_challenge_method:'S256',access_type:'offline',prompt:'select_account consent'});
    return new Response(null,{status:302,headers:{...headers,location:'https://accounts.google.com/o/oauth2/v2/auth?'+args,
      'set-cookie':'__Host-cove='+state+'.'+verifier+'.'+nonce+'; Secure; HttpOnly; SameSite=Lax; Path=/; Max-Age=600'}})
   }
   if(request.method==='GET'&&u.pathname==='/callback'){
    stage='COVE-GOOGLE-EXCHANGE';
    const state=u.searchParams.get('state');
    const cookie=(request.headers.get('cookie')||'').split(/; */).find(v=>v.startsWith('__Host-cove='))?.slice(12).split('.');
    if(!state||!u.searchParams.get('code')||cookie?.length!==3||cookie[0]!==state)return screen('Sign-in cancelled','<a href="/">Try again</a>');
    await ready(env);
    const token=await google(env,{grant_type:'authorization_code',code:u.searchParams.get('code'),code_verifier:cookie[1],redirect_uri});
    // The ID token is received directly from Google's HTTPS token endpoint.
    if(typeof token.refresh_token!=='string'||!token.refresh_token)fail('COVE-GOOGLE-REFRESH');
    if(!token.scope?.split(' ').some(x=>['https://www.googleapis.com/auth/drive.appdata','https://www.googleapis.com/auth/drive.appfolder'].includes(x)))fail('COVE-GOOGLE-SCOPE');
    stage='COVE-GOOGLE-IDENTITY';
    const claims=JSON.parse(dec.decode(decode(token.id_token.split('.')[1])));
    if(claims.nonce!==cookie[2]||claims.aud!==env.GOOGLE_CLIENT_ID||typeof claims.sub!=='string'||!claims.sub||!['accounts.google.com','https://accounts.google.com'].includes(claims.iss)||!(claims.exp>Date.now()/1000))fail('COVE-GOOGLE-IDENTITY');
    const owner=encode(await crypto.subtle.digest('SHA-256',enc.encode('cove:'+claims.sub)));
    stage='COVE-SESSION-KEY';
    const ticket=await seal(env,{owner,refresh:token.refresh_token});
    const code=Array.from(random(12),v=>'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'[v%32]).join('');
    stage='COVE-PAIRING-STORE';
    await room(env,'pair:'+code).putTicket({ticket,owner,expiry:Date.now()+300000});
    return screen('Link your device','<p>In Cove open Settings → Profiles → Connect Google Drive. Enter the full code within five minutes.</p><strong style="overflow-wrap:anywhere">'+u.hostname.split('.')[1]+'.'+code+'</strong><p>Use a different code for each device. Close this page after pairing.</p>')
   }
   if(request.method!=='POST'||!request.headers.get('content-type')?.startsWith('application/json'))return problem('Invalid request');
   if(+request.headers.get('content-length')>MAX)return problem('Save too large');
   const body=await jsonBody(request);
   if(u.pathname==='/claim'&&/^[A-Z2-9]{12}$/.test(body.code)){
    stage='COVE-PAIRING-STORE';
    const pair=await room(env,'pair:'+body.code).claim();
    return pair?reply(pair):problem('Code expired or already used. Get a new code.')
   }
   if(u.pathname!=='/sync')return problem('Unknown operation');
   let session;
   try{const auth=request.headers.get('authorization');if(!auth?.startsWith('Bearer ')||auth.length>4096)throw Error();session=await unseal(env,auth.slice(7));if(!/^[A-Za-z0-9_-]{43}$/.test(session.owner)||typeof session.refresh!=='string')throw Error()}catch{return problem('Reconnect Google Drive.',401)}
   if(body.owner!==session.owner)return problem('Wrong Google account.',403);
   stage='COVE-LOCAL-SAVE';
   const data=globalThis.CoveSave.clean(body.save);
   stage='COVE-DRIVE-RPC';
   const revision=typeof body.revision==='string'&&/^[A-Za-z0-9_-]{1,200}:\d{1,30}$/.test(body.revision)?body.revision:null;
   const result=await room(env,'drive:'+session.owner).sync(session.refresh,data,{
    v2:body.protocol===2,revision,readOnly:body.readOnly===true
   });
   if(result?.errorCode&&Object.hasOwn(failures,result.errorCode))fail(result.errorCode);
   return reply(result)
  }catch(e){const code=e instanceof FlowError?e.code:Object.hasOwn(failures,e?.message)?e.message:stage;
   if(login)return signInProblem(code);
   if(code==='COVE-GOOGLE-GRANT')return problem('Reconnect Google Drive.',401);
   return reply({error:'Sync failed. Local saves are safe. ('+code+')'},503)
  }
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
 async sync(refresh,save,options={}){
  const work=this.queue.then(async()=>{
   try{
    const token=await google(this.env,{grant_type:'refresh_token',refresh_token:refresh});
    if(typeof token.access_token!=='string')fail('COVE-GOOGLE-EXCHANGE');
    if(typeof token.scope==='string'&&!token.scope.split(' ').some(x=>['https://www.googleapis.com/auth/drive.appdata','https://www.googleapis.com/auth/drive.appfolder'].includes(x)))fail('COVE-DRIVE-SCOPE');
    return await syncDrive(token.access_token,save,fetch,options)
   }catch(e){
    const errorCode=e instanceof FlowError?e.code:Object.hasOwn(failures,e?.message)?e.message:'COVE-DRIVE';
    return {errorCode}
   }
  });
  this.queue=work.then(()=>{},()=>{});
  return work
 }
}
