'use strict'
const assert=require('node:assert/strict'),drive=require('./drive')
async function run(){
 let backend='kwallet6',accept=true,questions=0
 const disk={},storage={isEncryptionAvailable:()=>backend!=='locked',getSelectedStorageBackend:()=>backend,
  encryptString:s=>Buffer.from('test:'+s),decryptString:b=>b.toString().slice(5)}
 const open=()=>drive(storage,async()=>{questions++;return accept},k=>disk[k],(k,v)=>{disk[k]=v;return true})
 const a=open()
 a.remember('a','old',await a.mode())
 assert.equal(questions,0)
 assert.equal(open().token('a'),'old')
 const before=JSON.stringify(disk)
 for(backend of ['locked','basic_text','unknown']){
  accept=false
  await assert.rejects(a.mode(),/cancelled/)
  accept=true
  assert.throws(()=>open().token('a'),/keyring/)
  a.remember('a','temp',await a.mode())
  a.remember('b','second',await a.mode())
  assert.equal(a.token('a'),'temp')
  assert.equal(a.token('b'),'second')
  assert.equal(JSON.stringify(disk),before)
  assert.throws(()=>open().token('b'),/Reconnect/)
  a.forget('b')
  assert.throws(()=>a.token('b'),/Reconnect/)
 }
 backend='kwallet6'
 assert.equal(open().token('a'),'old')
 const kind=await a.mode()
 backend='basic_text'
 assert.throws(()=>a.remember('a','unsafe',kind),/unavailable/)
 backend='kwallet6'
 a.remember('a','new',await a.mode())
 assert.equal(a.token('a'),'new')
 a.forget('a')
 assert.throws(()=>open().token('a'),/Reconnect/)
 console.log('Drive storage checks passed')
}
run().catch(e=>{console.error(e);process.exitCode=1})
