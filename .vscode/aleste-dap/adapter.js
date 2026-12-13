const path = require('path');
const { spawn } = require('child_process');

const binUnix = path.resolve(__dirname, '../../tools/aleste-dap');
let p;

if (process.platform === 'win32') {
    const m = /^([a-zA-Z]):\\(.*)$/.exec(binUnix);
    const wslBin = m
        ? '/mnt/' + m[1].toLowerCase() + '/' + m[2].replace(/\\/g, '/')
        : binUnix.replace(/\\/g, '/');
    p = spawn('wsl.exe', [wslBin], { stdio: 'inherit' });
} else {
    p = spawn(binUnix, [], { stdio: 'inherit' });
}

p.on('exit', code => process.exit(code || 0));
