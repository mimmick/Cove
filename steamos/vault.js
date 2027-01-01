'use strict'
const {scrypt,randomBytes,createCipheriv,createDecipheriv}=require('node:crypto')
const derive=require('node:util').promisify(scrypt)
const key=(pass,salt)=>derive(pass,salt,32,{N:32768,r:8,p:3,maxmem:64*1024*1024})
async function seal(slot,ticket,pass){
 if(typeof pass!=='string'||pass.length<12||pass.length>256)throw Error('Use 12–256 characters.')
 const salt=randomBytes(16),iv=randomBytes(12)
 const k=await key(pass,salt)
 try{
  const c=createCipheriv('aes-256-gcm',k,iv)
  c.setAAD(Buffer.from('Cove-Drive-v1:'+slot))
  const bytes=Buffer.concat([c.update(ticket,'utf8'),c.final()])
  return {v:1,data:Buffer.concat([salt,iv,c.getAuthTag(),bytes]).toString('base64')}
 }finally{k.fill(0)}
}
async function open(slot,record,pass){
 if(record.v!==1||typeof record.data!=='string'||record.data.length>1048576)throw Error('Invalid Drive login.')
 const b=Buffer.from(record.data,'base64')
 const k=await key(pass,b.subarray(0,16))
 try{
  const d=createDecipheriv('aes-256-gcm',k,b.subarray(16,28))
  d.setAAD(Buffer.from('Cove-Drive-v1:'+slot))
  d.setAuthTag(b.subarray(28,44))
  return Buffer.concat([d.update(b.subarray(44)),d.final()]).toString('utf8')
 }catch{throw Error('Could not unlock Drive. Check your Cove passphrase or reconnect.')}
 finally{k.fill(0)}
}
module.exports={seal,open}
