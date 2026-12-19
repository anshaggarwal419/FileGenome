const { contextBridge, ipcRenderer } = require('electron');

// Expose only a single narrow, user-initiated operation to React.
contextBridge.exposeInMainWorld('filegenome', {
    chooseFolder: () => ipcRenderer.invoke('filegenome:choose-folder')
});
