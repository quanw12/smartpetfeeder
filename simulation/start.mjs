import { randomBytes, scryptSync } from 'node:crypto';
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, symlinkSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { createServer as createTcpServer } from 'node:net';
import { join } from 'node:path';
import { createInterface } from 'node:readline';
import { DatabaseSync } from 'node:sqlite';
import { setTimeout as sleep } from 'node:timers/promises';
import aedes from 'aedes';
import express from 'express';
import mqtt from 'mqtt';
import RED from 'node-red';
import { installLocalServices } from './services.mjs';
import { configureWokwiControls, prepareWokwi } from './wokwi-profile.mjs';

const projectDir = import.meta.dirname;
const useWokwi = process.argv.includes('--wokwi');
const localRun = join(projectDir, '.run');
const run = useWokwi ? join(localRun, 'wokwi') : localRun;
const host = '127.0.0.1';
const webPort = Number(process.env.SIM_WEB_PORT ?? (useWokwi ? 4890 : 4880));
const mqttPort = Number(process.env.SIM_MQTT_PORT ?? 4883);
const smtpPort = Number(process.env.SIM_SMTP_PORT ?? (useWokwi ? 4895 : 4885));
const webUrl = `http://${host}:${webPort}`;
const program = join(run, 'firmware.exe');
if (!useWokwi && !existsSync(program)) throw new Error('Chạy build.ps1 để biên dịch firmware trước.');
const wokwi = useWokwi ? prepareWokwi(run) : null;
const mqttUrl = wokwi?.url ?? `mqtt://${host}:${mqttPort}`;
const topicRoot = wokwi?.topic ?? 'feeder';

const flows = ['quan', 'thuan'].flatMap(name => JSON.parse(
    readFileSync(join(projectDir, '..', 'node-red', `flows_${name}.json`), 'utf8'),
));
const brokerNode = flows.find(node => node.type === 'mqtt-broker');
Object.assign(brokerNode, { broker: mqttUrl, port: '' });
for (const node of flows) {
    if (node.type.startsWith('mqtt ') && node.topic?.startsWith('feeder/')) {
        node.topic = `${topicRoot}/${node.topic.slice('feeder/'.length)}`;
    }
}
if (useWokwi) configureWokwiControls(flows);
const email = flows.find(node => node.type === 'e-mail');
Object.assign(email, { server: host, port: String(smtpPort), secure: false, authtype: 'NONE', dname: 'Hộp thư demo' });
const emailBody = flows.find(node => node.name === 'Soạn email');
emailBody.func = emailBody.func.replace("to: env.get('EMAIL_TO'),", "from: 'feeder@example.invalid', to: env.get('EMAIL_TO'),");
const dbFile = join(run, 'users.db');
flows.find(node => node.type === 'sqlitedb').db = dbFile;
const chartRefresh = flows.find(node => node.id === '1d2f000000004003');
chartRefresh.repeat = '2';
const dashboard = flows.find(node => node.type === 'ui-page' && node.path === '/feeder');
dashboard.breakpoints.find(point => point.name === 'Desktop').px = 900;
const levelGauge = flows.find(node => node.id === '7a1c000000001005');
levelGauge.units = '';

mkdirSync(run, { recursive: true });
const runtimeModules = join(run, 'node_modules');
if (!existsSync(runtimeModules)) symlinkSync(join(projectDir, 'node_modules'), runtimeModules, 'junction');
writeFileSync(join(run, 'flows.json'), JSON.stringify(flows, null, 2));
const db = new DatabaseSync(dbFile);
db.exec(flows.find(node => node.name === 'Tạo bảng users').sql);
const salt = randomBytes(16);
db.prepare(`INSERT OR IGNORE INTO users (ten_dang_nhap, mat_khau_hash, muoi, tao_luc)
    VALUES (?, ?, ?, ?)`).run('demo', scryptSync('anthu2026', salt, 64).toString('hex'),
    salt.toString('hex'), new Date().toISOString());
db.close();

Object.assign(process.env, {
    SUPABASE_URL: webUrl, SUPABASE_KEY: 'simulation', NTFY_URL: `${webUrl}/ntfy`, NTFY_TOPIC: 'demo',
    EMAIL_TO: 'demo@example.invalid', GEMINI_BASE_URL: webUrl, GEMINI_API_KEY: 'simulation',
});

const state = { distance: 12, angle: 0, online: false, level: null, feed: null, events: [] };
let sequence = 0;
function record(kind, data) {
    const event = { id: ++sequence, at: new Date().toISOString(), kind, data };
    state.events.unshift(event);
    if (state.events.length > 120) state.events.pop();
}

const app = express();
app.disable('x-powered-by');
app.use(express.json());
const smtp = installLocalServices(app, record);
smtp.on('error', error => console.error('SMTP:', error.message));
const server = createServer(app);
const broker = useWokwi ? null : aedes();
const mqttServer = broker ? createTcpServer(broker.handle) : null;
const listen = (socket, port) => new Promise((resolve, reject) => {
    socket.once('error', reject);
    socket.listen(port, host, resolve);
});
if (mqttServer) await listen(mqttServer, mqttPort);
await listen(smtp, smtpPort);
await listen(server, webPort);

const client = await mqtt.connectAsync(mqttUrl, {
    clientId: `feeder-audit-${randomBytes(6).toString('hex')}`,
    connectTimeout: 10000,
    ...(useWokwi ? {} : { will: { topic: 'feeder/online', payload: '{"online":false}', retain: true } }),
});
let firmware;
client.on('error', error => record('error', { message: error.message }));
client.on('offline', () => firmware?.stdin.write('offline\n'));
client.on('connect', () => firmware?.stdin.write('online\n'));
client.on('message', (topic, payload) => {
    const channel = topic.slice(topicRoot.length + 1);
    let data;
    try { data = JSON.parse(payload); } catch { return; }
    record('mqtt', { topic, payload: data });
    if (channel === 'online') state.online = data?.online === true;
    if (channel === 'level') state.level = data;
    if (channel === 'status') state.feed = data;
    if (channel === 'cmd/feed') firmware?.stdin.write(`feed\t${JSON.stringify(data)}\n`);
});
await client.subscribeAsync(`${topicRoot}/#`);

if (wokwi) {
    app.get('/', (_req, res) => res.redirect('/dashboard/feeder'));
    app.get('/wokwi-source/:file', (req, res) => {
        const file = req.params.file;
        if (!Object.hasOwn(wokwi.files, file)) return res.sendStatus(404);
        res.type('text/plain').sendFile(join(run, 'circuit', file), { headers: { 'Content-Type': 'text/plain; charset=utf-8' } });
    });
} else {
    app.get('/', (_req, res) => res.sendFile(join(projectDir, 'index.html')));
}
app.get('/api/simulation', (_req, res) => res.json(state));
let distanceChanged = 0;
app.post('/api/simulation/distance', (req, res) => {
    const cm = req.body?.cm;
    if (typeof cm !== 'number' || !Number.isFinite(cm) || cm < 2 || cm > 400) return res.sendStatus(400);
    if (!firmware) return res.sendStatus(503);
    distanceChanged = Date.now();
    state.distance = cm;
    firmware.stdin.write(`distance\t${cm}\n`);
    res.sendStatus(204);
});
app.post('/api/simulation/next', async (_req, res) => {
    if (!firmware || !state.level || state.angle !== 0) return res.sendStatus(409);
    await sleep(Math.max(0, 1050 - (Date.now() - distanceChanged)));
    if (!firmware || state.angle !== 0) return res.sendStatus(409);
    firmware.stdin.write('next\n');
    res.sendStatus(204);
});

RED.init(server, { uiHost: host, userDir: run, flowFile: 'flows.json', httpAdminRoot: '/editor', httpNodeRoot: '/' });
app.use('/editor', RED.httpAdmin);
app.use('/', RED.httpNode);
await RED.start();

if (!useWokwi) {
    await sleep(1200);
    firmware = spawn(program, [], { windowsHide: true, stdio: ['pipe', 'pipe', 'inherit'] });
    firmware.stdin.on('error', error => record('error', { message: error.message }));
    firmware.on('error', error => record('error', { message: error.message }));
    firmware.on('exit', code => {
        record('error', { message: `Firmware đã thoát (${code}).` });
        firmware = undefined;
        client.publish('feeder/online', '{"online":false}', { retain: true });
    });
    createInterface({ input: firmware.stdout }).on('line', line => {
        const [kind, first, second, third] = line.split('\t', 4);
        if (kind === 'SERVO') {
            state.angle = Number(first);
            record('servo', { angle: state.angle });
        } else if (kind === 'MQTT') {
            client.publish(first, third, { retain: second === '1' });
        } else if (kind === 'LOG') {
            record('serial', { message: first });
        }
    });
}

console.log(`\nMô phỏng: ${webUrl}\nDashboard: ${webUrl}/dashboard/feeder\n`);
async function stop() {
    firmware?.stdin.end();
    await RED.stop();
    await client.endAsync();
    broker?.close();
    smtp.close();
    mqttServer?.close();
    server.close();
}
process.once('SIGINT', stop);
process.once('SIGTERM', stop);
