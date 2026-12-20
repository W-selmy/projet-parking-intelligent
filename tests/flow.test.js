const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '..');
const load = name => JSON.parse(fs.readFileSync(path.join(root, name), 'utf8'));
const original = load('parking_dashboard_flow_v2.json');
const demo = load('parking_dashboard_demo.json');
const memory = new Map();
const flow = {get: key => memory.get(key), set: (key, value) => memory.set(key, value)};
const run = (nodes, id, payload) => new Function('msg', 'flow', nodes.find(n => n.id === id).func)({payload}, flow);
test('both flows have unique IDs and valid wire destinations', () => {
    for (const nodes of [original, demo]) {
        const ids = new Set(nodes.map(n => n.id));
        assert.equal(ids.size, nodes.length);
        for (const node of nodes) for (const port of node.wires || []) for (const id of port) assert.ok(ids.has(id), id);
    }
});
test('demo is offline and all scenarios pass through original telemetry processing', () => {
    assert.ok(!demo.some(n => n.type.startsWith('mqtt')));
    for (const state of ['LIBRE', 'OCCUPEE', 'INCOHERENT', 'INCONNU']) {
        const [telemetry] = run(demo, 'demo_source', state);
        const result = run(original, 'fn_tel', telemetry.payload);
        assert.equal(result[3].payload, state);
        assert.equal(result[0] === null, state === 'INCONNU');
        if (state === 'OCCUPEE') assert.ok(result[0].payload < 20);
        if (state === 'LIBRE') assert.ok(result[0].payload >= 20);
    }
    assert.equal(run(demo, 'demo_source', 'PAUSE')[0], null);
});
test('telemetry rejects missing distance and applies configured threshold', () => {
    assert.equal(run(original, 'fn_tel', {}), null);
    run(original, 'fn_seuil', {seuil_cm: 40});
    const result = run(original, 'fn_tel', {distance: {value: 30, valid: true}, ir: 0, etat: 'LIBRE'});
    assert.match(result[2].payload, /Objet proche/);
});
