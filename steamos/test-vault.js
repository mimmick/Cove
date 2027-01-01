'use strict'
const assert=require('node:assert/strict'),vault=require('./vault')
async function test(){
 const pass='temporary test passphrase',ticket='example.ticket'
 const a=await vault.seal('main',ticket,pass)
 assert(!JSON.stringify(a).includes(pass)&&!JSON.stringify(a).includes(ticket))
 assert.notDeepEqual(a,await vault.seal('main',ticket,pass))
 assert.equal(await vault.open('main',a,pass),ticket)
 await assert.rejects(vault.open('other',a,pass))
 await assert.rejects(vault.open('main',a,'incorrect phrase'))
 const b=Buffer.from(a.data,'base64');b[44]^=1
 await assert.rejects(vault.open('main',{v:1,data:b.toString('base64')},pass))
 await assert.rejects(vault.seal('main',ticket,'short'))
 console.log('Passphrase checks passed')
}
test().catch(e=>{console.error(e);process.exitCode=1})
