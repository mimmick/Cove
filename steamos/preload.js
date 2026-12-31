const {contextBridge,ipcRenderer}=require('electron')
contextBridge.exposeInMainWorld('deck',{
 ask:(op,args)=>JSON.stringify(ipcRenderer.sendSync('ask',op,JSON.parse(args))??null),
 listen:fn=>ipcRenderer.on('message',(_,name,...args)=>fn(name,...args)),
 input:(...args)=>ipcRenderer.send('input',...args)
})