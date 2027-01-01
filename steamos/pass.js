'use strict'
const [first,again]=document.querySelectorAll('input')
const create=location.hash==='#create'
if(create){
 document.querySelector('h1').textContent='Remember Google Drive'
 document.querySelector('p').textContent='Choose a separate Cove passphrase of at least 12 characters. It protects this profile’s login on this device. If forgotten, reconnect Drive.'
 again.hidden=false
 document.querySelector('button').textContent='Save and connect'
}
document.querySelector('form').onsubmit=e=>{
 e.preventDefault()
 if(create&&(first.value.length<12||first.value!==again.value)){
  document.querySelector('#error').textContent='Enter matching passphrases of at least 12 characters.'
  return
 }
 window.vault.submit(first.value)
 first.value=again.value=''
}
document.querySelector('button[type=button]').onclick=()=>window.close()
document.onkeydown=e=>{if(e.key==='Escape')window.close()}
