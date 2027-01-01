'use strict'
// Only the Electron main process holds tickets. Never use Linux basic_text.
module.exports=function drive(storage,confirmSession,read,write){
 const temporary=new Map()
 function secure(){
  try{return storage.isEncryptionAvailable() && !['basic_text','unknown'].includes(storage.getSelectedStorageBackend())}
  catch{return false}
 }
 async function mode(){
  if(secure())return 'encrypted'
  if(await confirmSession())return 'temporary'
  throw Error('Drive connection cancelled. Local lists are unchanged.')
 }
 function remember(slot,ticket,kind){
  if(kind==='temporary'){temporary.set(slot,ticket);return}
  if(kind!=='encrypted'||!secure())throw Error('Keyring unavailable. Reconnect Google Drive.')
  const encrypted=storage.encryptString(ticket).toString('base64')
  if(!write(slot,encrypted))throw Error('Could not save Drive connection.')
  temporary.delete(slot)
 }
 function locked(slot){return !temporary.has(slot)&&read(slot)?.v===1}
 function token(slot){
  if(locked(slot))throw Error('Open Profiles → Unlock Google Drive.')
  if(temporary.has(slot))return temporary.get(slot)
  const encrypted=read(slot)
  if(!encrypted)throw Error('Reconnect Google Drive for this session.')
  if(secure()){
   try{return storage.decryptString(Buffer.from(encrypted,'base64'))}catch{}
  }
  throw Error('Unlock the desktop keyring and restart Cove, or reconnect Drive for this session.')
 }
 function forget(slot){
  temporary.delete(slot)
  return write(slot,undefined)
 }
 return {mode,remember,token,forget,locked}
}
