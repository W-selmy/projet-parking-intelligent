// Build an offline demonstration from the original dashboard; no broker is contacted.
const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '..');
const original = JSON.parse(fs.readFileSync(path.join(root, 'parking_dashboard_flow_v2.json'), 'utf8'));
const removed = new Set(original.filter(n => n.type === 'mqtt in' || n.type === 'mqtt-broker').map(n => n.id));
const nodes = original.filter(n => !removed.has(n.id));
nodes.find(n => n.type === 'tab').label = 'Parking — simulation logicielle';
nodes.find(n => n.id === 'fn_status').func = "msg.payload = msg.payload === 'online' ? 'Simulateur en ligne (ESP32 non connecté)' : 'Simulateur en pause'; return msg;";
const source = {
    id: 'demo_source', type: 'function', z: 'tab_parking', name: 'Simuler les capteurs', outputs: 3,
    x: 170, y: 160, wires: [['fn_tel', 'trg_frais'], ['fn_seuil'], ['fn_status']],
    func: `
if (msg.payload && msg.payload !== 'tick') flow.set('demo_scenario', msg.payload);
const scenario = flow.get('demo_scenario') || 'LIBRE';
if (scenario === 'PAUSE') {
    return [null, null, {payload: 'offline'}];
}
const seq = (flow.get('demo_seq') || 0) + 1;
flow.set('demo_seq', seq);
const valid = scenario !== 'INCONNU';
const distance = valid ? Number(((scenario === 'OCCUPEE' ? 10 : 100) + Math.sin(seq / 3) * 2).toFixed(1)) : -1;
const ir = scenario === 'OCCUPEE' || scenario === 'INCOHERENT' ? 1 : 0;
return [{payload: {seq, distance: {value: distance, unit: 'cm', valid}, ir, etat: scenario}},
    {payload: {seuil_cm: 20}}, {payload: 'online'}];`
};
nodes.push(source);
nodes.push({id: 'demo_tick', type: 'inject', z: 'tab_parking', name: 'Toutes les secondes', props: [{p: 'payload'}], payload: 'tick', payloadType: 'str', repeat: '1', once: true, onceDelay: '1', x: 160, y: 60, wires: [['demo_source']]});
const scenarios = ['LIBRE', 'OCCUPEE', 'INCOHERENT', 'INCONNU', 'PAUSE'];
nodes.push({id: 'demo_group', type: 'ui-group', name: 'Simulation logicielle — sans ESP32', page: 'ui_page', width: '12', height: '1', order: 0, showTitle: true, visible: 'true', disabled: 'false'});
scenarios.forEach((scenario, i) => {
    nodes.push({id: 'demo_' + scenario, type: 'inject', z: 'tab_parking', name: scenario, props: [{p: 'payload'}], payload: scenario, payloadType: 'str', x: 140, y: 820 + i * 60, wires: [['demo_source']]});
    nodes.push({id: 'demo_btn_' + scenario, type: 'ui-button', z: 'tab_parking', group: 'demo_group', name: scenario, label: scenario, order: i + 1, width: '2', height: '1', payload: scenario, payloadType: 'str', topic: '', topicType: 'str', enableClick: true, icon: '', iconPosition: 'left', buttonColor: '#1565c0', textColor: '#ffffff', className: '', x: 400, y: 820 + i * 60, wires: [['demo_source']]});
});
nodes.push({id: 'demo_visual', type: 'ui-template', z: 'tab_parking', group: 'g_place', name: 'Vue de la place simulée', order: 2, width: '12', height: '3', templateScope: 'local', storeOutMessages: true, passthru: false, resendOnRefresh: true, x: 900, y: 820, wires: [[]], format: `<template>
<div style="background:#10253a;border-radius:12px;padding:14px;color:white;display:flex;align-items:center;justify-content:space-around;gap:24px">
<svg viewBox="0 0 330 135" style="width:330px;max-width:55%" role="img" aria-label="Représentation de la place de parking">
<rect x="6" y="6" width="318" height="123" rx="8" fill="#1d364f" stroke="#d5e5f0" stroke-width="3" stroke-dasharray="12 7"/>
<text v-if="state === 'LIBRE'" x="165" y="90" text-anchor="middle" fill="#7aeca0" font-size="65" font-family="sans-serif">P</text>
<g v-else-if="state === 'OCCUPEE'" transform="translate(83 25)"><rect width="164" height="85" rx="26" fill="#f56868"/><rect x="36" y="9" width="90" height="67" rx="15" fill="#b1ddf8"/><rect x="63" y="9" width="36" height="67" fill="#e65353"/><rect x="-6" y="10" width="18" height="15" rx="4" fill="#101820"/><rect x="-6" y="61" width="18" height="15" rx="4" fill="#101820"/><rect x="152" y="10" width="18" height="15" rx="4" fill="#101820"/><rect x="152" y="61" width="18" height="15" rx="4" fill="#101820"/></g>
<text v-else x="165" y="88" text-anchor="middle" fill="#ffb454" font-size="62">?</text>
</svg><div><div style="font-size:12px;letter-spacing:2px;color:#a8c6dd">SIMULATION LOGICIELLE</div><div style="font-size:24px;font-weight:700;margin:8px 0">Place A01</div><div>{{ state }}</div><div style="font-size:12px;color:#a8c6dd;margin-top:8px">Données synthétiques • aucun matériel connecté</div></div>
</div></template><script>export default {computed:{state(){return this.msg?.payload || 'INCONNU'}}}</script>`});
nodes.find(n => n.id === 'fn_tel').wires[3].push('demo_visual');
fs.writeFileSync(path.join(root, 'parking_dashboard_demo.json'), JSON.stringify(nodes, null, 2) + '\n');
console.log('Generated parking_dashboard_demo.json (' + nodes.length + ' nodes, no MQTT connection)');
