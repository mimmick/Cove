const {contextBridge,ipcRenderer}=require('electron')
contextBridge.exposeInMainWorld('vault',{submit:value=>ipcRenderer.send('cove-pass',value)})
