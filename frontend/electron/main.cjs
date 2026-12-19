const { app, BrowserWindow, dialog, ipcMain } = require('electron');
const { spawn, execFile } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const net = require('node:net');

app.setName('FileGenome');
const ROOT = path.resolve(__dirname, '..', '..');
const PACKAGED = app.isPackaged;
const RESOURCES = PACKAGED ? path.join(process.resourcesPath, 'filegenome') : ROOT;
const WORK_ROOT = PACKAGED ? path.join(app.getPath('userData'), 'storage') : ROOT;
const HOST = '127.0.0.1';
const PORT = 8001;
const ORIGIN = 'http://' + HOST + ':' + PORT;
const UI_URL = ORIGIN + '/ui/';
const HEALTH_URL = ORIGIN + '/api/health';
const STARTUP_TIMEOUT = 30000;

const PYTHON = process.platform === 'win32'
    ? path.join(ROOT, '.venv', 'Scripts', 'python.exe')
    : path.join(ROOT, '.venv', 'bin', 'python');

const ENGINE = PACKAGED
    ? path.join(RESOURCES, 'engine', 'filegenome.exe')
    : path.join(ROOT, 'build', 'filegenome.exe');
const UI_DIR = PACKAGED ? path.join(RESOURCES, 'ui') : path.join(ROOT, 'frontend', 'dist');
const INDEX_HTML = path.join(UI_DIR, 'index.html');
const BACKEND_PROGRAM = PACKAGED
    ? path.join(RESOURCES, 'backend', 'filegenome-backend', 'filegenome-backend.exe')
    : PYTHON;

let mainWindow = null;
let backendProcess = null;
let backendLog = '';
let startupError = null;
let shuttingDown = false;
let shutdownComplete = false;
let backendReady = false;

function logBackend(chunk) {
    const text = chunk.toString();
    backendLog = (backendLog + text).slice(-4000);
    process.stdout.write(text);
}

function sleep(ms) {
    return new Promise(resolve => setTimeout(resolve, ms));
}

function isPortOccupied() {
    return new Promise((resolve, reject) => {
        const socket = net.createConnection({ host: HOST, port: PORT });

        socket.once('connect', () => {
            socket.destroy();
            resolve(true);
        });

        socket.once('error', error => {
            socket.destroy();
            if (error.code === 'ECONNREFUSED') resolve(false);
            else reject(error);
        });

        socket.setTimeout(1500, () => {
            socket.destroy();
            reject(new Error('Could not check backend port ' + PORT));
        });
    });
}

async function waitForBackend() {
    const deadline = Date.now() + STARTUP_TIMEOUT;

    while (Date.now() < deadline) {
        if (startupError) throw startupError;

        if (!backendProcess || backendProcess.exitCode !== null ||
            backendProcess.signalCode !== null) {
            throw new Error('FastAPI exited before startup.\n' + backendLog);
        }

        try {
            const response = await fetch(HEALTH_URL, {
                signal: AbortSignal.timeout(1200)
            });

            if (response.ok) {
                const health = await response.json();
                if (health.status === 'running' &&
                    health.engine_available === true) {

                    const ui = await fetch(UI_URL, {
                        signal: AbortSignal.timeout(1200)
                    });

                    if (ui.ok && (await ui.text()).includes('FileGenome')) {
                        backendReady = true;
                        return;
                    }
                }
            }
        } catch (error) {
            // Connection refused is expected while Uvicorn starts.
        }

        await sleep(250);
    }

    throw new Error('FastAPI did not become ready within 30 seconds.\n' + backendLog);
}

async function startBackend() {
    for (const [location, hint] of [
        [BACKEND_PROGRAM, PACKAGED ? 'The bundled backend is missing.' : 'The Python virtual environment is missing.'],
        [ENGINE, 'The C++ executable is missing. Run cmake --build build.'],
        [INDEX_HTML, 'The React build is missing. Run npm run build.']
    ]) {
        if (!fs.existsSync(location)) throw new Error(hint + '\n' + location);
    }

    if (await isPortOccupied()) {
        throw new Error(
            'Port 8001 is already in use. Stop the old FastAPI terminal ' +
            'with Ctrl+C, then launch FileGenome again.'
        );
    }

    console.log('Starting FileGenome backend on ' + ORIGIN);

    fs.mkdirSync(path.join(WORK_ROOT, 'database'), { recursive: true });

    const args = PACKAGED ? [] : [
        '-m', 'uvicorn', 'backend.desktop:app',
        '--host', HOST, '--port', String(PORT)
    ];

    const env = { ...process.env };
    if (PACKAGED) {
        env.FILEGENOME_DATA_ROOT = WORK_ROOT;
        env.FILEGENOME_ENGINE_PATH = ENGINE;
        env.FILEGENOME_UI_DIR = UI_DIR;
    }

    backendProcess = spawn(BACKEND_PROGRAM, args, {
        cwd: WORK_ROOT,
        env,
        windowsHide: true,
        stdio: ['ignore', 'pipe', 'pipe'],
        shell: false
    });

    backendProcess.stdout.on('data', logBackend);
    backendProcess.stderr.on('data', logBackend);

    backendProcess.once('error', error => {
        startupError = error;
    });

    backendProcess.once('exit', (code, signal) => {
        console.log('FileGenome backend stopped:', code, signal);
        if (backendReady && !shuttingDown && mainWindow && !mainWindow.isDestroyed()) {
            dialog.showMessageBox(mainWindow, {
                type: 'warning',
                title: 'Backend stopped',
                message: 'The FileGenome backend stopped unexpectedly.',
                detail: 'Close and restart FileGenome to reconnect.',
                buttons: ['OK']
            }).catch(() => {});
        }
    });

    await waitForBackend();
}

function isTrustedRenderer(event) {
    return mainWindow && !mainWindow.isDestroyed() &&
        event.sender === mainWindow.webContents &&
        event.senderFrame && event.senderFrame.parent === null &&
        event.senderFrame.url === UI_URL;
}

ipcMain.handle('filegenome:choose-folder', async event => {
    if (!isTrustedRenderer(event)) {
        throw new Error('Untrusted folder-selection request.');
    }

    const result = await dialog.showOpenDialog(mainWindow, {
        title: 'Select a folder to analyze',
        buttonLabel: 'Select folder',
        properties: ['openDirectory']
    });

    return result.canceled ? null : (result.filePaths[0] || null);
});

function createWindow() {
    mainWindow = new BrowserWindow({
        width: 1440,
        height: 950,
        minWidth: 800,
        minHeight: 600,
        title: 'FileGenome',
        backgroundColor: '#f4f7fb',
        autoHideMenuBar: true,
        show: false,
        webPreferences: {
            preload: path.join(__dirname, 'preload.cjs'),
            contextIsolation: true,
            nodeIntegration: false,
            sandbox: true,
            webSecurity: true
        }
    });

    mainWindow.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));

    mainWindow.webContents.on('will-navigate', (event, url) => {
        if (url !== UI_URL) event.preventDefault();
    });

    mainWindow.webContents.session.setPermissionRequestHandler(
        (_contents, _permission, callback) => callback(false)
    );
    mainWindow.webContents.session.setPermissionCheckHandler(() => false);

    mainWindow.once('ready-to-show', () => {
        if (mainWindow && !mainWindow.isDestroyed()) mainWindow.show();
    });

    // Avoid interrupting an active scan when the user closes the window.
    let closingCheck = false;
    let allowClose = false;

    mainWindow.on('close', event => {
        if (allowClose || shuttingDown) return;
        event.preventDefault();
        if (closingCheck) return;
        closingCheck = true;

        (async () => {
            try {
                const response = await fetch(HEALTH_URL, {
                    signal: AbortSignal.timeout(1500)
                });
                if (response.ok && (await response.json()).scan_running) {
                    await dialog.showMessageBox(mainWindow, {
                        type: 'info',
                        title: 'Scan in progress',
                        message: 'Please wait for the current scan to finish before closing FileGenome.',
                        buttons: ['OK']
                    });
                    return;
                }
            } catch (error) {
                // If the backend is unavailable, closing still needs to work.
            }

            allowClose = true;
            if (mainWindow && !mainWindow.isDestroyed()) mainWindow.close();
        })().finally(() => { closingCheck = false; });
    });

    mainWindow.on('closed', () => { mainWindow = null; });

    return mainWindow.loadURL(UI_URL);
}

async function stopOwnedBackend() {
    const child = backendProcess;

    if (!child || !child.pid ||
        child.exitCode !== null || child.signalCode !== null) return;

    // On Windows, stop only the process tree launched by this Electron app.
    // This also cleans up a C++ scanner if an abnormal exit interrupted it.
    if (process.platform === 'win32') {
        await new Promise(resolve => {
            execFile('taskkill.exe', [
                '/PID', String(child.pid), '/T', '/F'
            ], { windowsHide: true, timeout: 5000 }, error => {
                if (error && child.exitCode === null) child.kill();
                resolve();
            });
        });
    } else {
        child.kill('SIGTERM');
    }
}

if (!app.requestSingleInstanceLock()) {
    app.quit();
} else {
    app.on('second-instance', () => {
        if (mainWindow && !mainWindow.isDestroyed()) {
            if (mainWindow.isMinimized()) mainWindow.restore();
            mainWindow.focus();
        }
    });

    app.whenReady().then(async () => {
        await startBackend();
        await createWindow();
    }).catch(error => {
        dialog.showErrorBox('FileGenome startup failed', error.message);
        app.quit();
    });

    app.on('window-all-closed', () => app.quit());

    app.on('before-quit', event => {
        if (shutdownComplete) return;
        event.preventDefault();
        if (shuttingDown) return;
        shuttingDown = true;

        stopOwnedBackend().catch(error => console.error(error))
            .finally(() => {
                shutdownComplete = true;
                app.quit();
            });
    });
}
