const path = require('node:path');
module.exports = {
    uiHost: '127.0.0.1',
    uiPort: Number(process.env.PARKING_PORT || 1881),
    flowFile: path.resolve(__dirname, '..', process.env.PARKING_MODE === 'hardware'
        ? 'parking_dashboard_flow_v2.json' : 'parking_dashboard_demo.json'),
    flowFilePretty: true,
    contextStorage: { default: { module: 'memory' } },
    functionGlobalContext: {},
    diagnostics: { enabled: false },
    runtimeState: { enabled: false },
    logging: { console: { level: 'info', metrics: false, audit: false } }
};
