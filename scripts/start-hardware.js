const { spawn } = require('node:child_process');
const path = require('node:path');
const runtime = path.resolve(__dirname, '../node-red');
const entry = require.resolve('node-red/red.js', { paths: [runtime] });
const child = spawn(process.execPath, [entry, '--userDir', runtime, '--settings', path.join(runtime, 'settings.js')], {
    cwd: runtime, stdio: 'inherit', env: { ...process.env, PARKING_MODE: 'hardware' }
});
child.on('exit', code => process.exit(code ?? 1));
