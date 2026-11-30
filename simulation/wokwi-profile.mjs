import { randomBytes } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const broker = 'broker.emqx.io';

export function prepareWokwi(runDir) {
    mkdirSync(runDir, { recursive: true });
    const configPath = join(runDir, 'wokwi.json');
    if (!existsSync(configPath)) {
        writeFileSync(configPath, JSON.stringify({ topic: `petfeeder/demo/${randomBytes(12).toString('hex')}` }));
    }
    const { topic } = JSON.parse(readFileSync(configPath, 'utf8'));
    if (!/^petfeeder\/demo\/[a-f0-9]{24}$/.test(topic)) throw new Error('Topic Wokwi không hợp lệ.');

    const firmwareDir = join(import.meta.dirname, '..', 'firmware', 'smart_pet_feeder');
    const wifiRetry = readFileSync(join(import.meta.dirname, 'wokwi', 'wifi-retry.inc'), 'utf8').trim();
    const source = readFileSync(join(firmwareDir, 'smart_pet_feeder.ino'), 'utf8').replace(/\r\n/g, '\n');
    // A shared demo contains only source code and a topic for simulated traffic.
    const sketch = source.replace(/^\/\*[\s\S]*?\*\/\s*/, '// Smart Pet Feeder | Wokwi circuit demo\n')
        .replace(/^\s*\/\/ (ID [12] —.*|[-=]+)\s*$/gm, '')
        .replace('#include "secrets.h"', `#include <esp_random.h>

#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASS ""
#define MQTT_HOST "${broker}"
#define MQTT_PORT 1883
#define MQTT_USER nullptr
#define MQTT_PASS nullptr
#define MQTT_USE_TLS 0`)
        .replaceAll('"feeder/', `"${topic}/`)
        .replace('CHU_KY_GUI_MS = 120000; // mỗi 2 phút gửi một lần', 'CHU_KY_GUI_MS = 5000; // demo refresh')
        .replace(/void ketNoiWifi\(\) \{[\s\S]*?\n\}(?=\n\nvoid giuKetNoiMqtt)/, wifiRetry)
        .replace('  ketNoiWifi();\n', '')
        .replace(/  uint64_t mac = ESP\.getEfuseMac\(\);\n  snprintf\(clientId,[\s\S]*?\(unsigned int\)mac\);/,
            '  snprintf(clientId, sizeof(clientId), "wokwi-feeder-%08lX", (unsigned long)esp_random());')
        .replace('mqtt.setKeepAlive(30);', 'mqtt.setKeepAlive(30);\n  mqtt.setSocketTimeout(4);')
        .replace('void loop() {\n  giuKetNoiMqtt();', 'void loop() {\n  giuKetNoiWifi();\n  giuKetNoiMqtt();')
        .replace('capNhatMucThucAn();\n}', 'capNhatMucThucAn();\n  delay(5);\n}');
    if (!sketch.includes('  giuKetNoiWifi();') || sketch.includes('void ketNoiWifi()')) {
        throw new Error('Không áp được phần kết nối lại Wi-Fi cho mạch Wokwi.');
    }
    const files = {
        'sketch.ino': sketch,
        'diagram.json': readFileSync(join(import.meta.dirname, 'wokwi', 'diagram.json'), 'utf8'),
        'libraries.txt': readFileSync(join(firmwareDir, 'libraries.txt'), 'utf8'),
    };
    const circuitDir = join(runDir, 'circuit');
    mkdirSync(circuitDir, { recursive: true });
    for (const [name, content] of Object.entries(files)) writeFileSync(join(circuitDir, name), content);
    return { url: `mqtts://${broker}:8883`, topic, files };
}

export function configureWokwiControls(flows) {
    const feed = flows.find(node => node.id === '1d2f00000000e002');
    feed.func = feed.func.replace("let giay = Number(flow.get('feedDurationS') ?? 1.5);", `if (!flow.get('wokwiOnline')) {
    return [null, { _client: msg._client, payload: 'Hộp đang Offline. Chờ Wokwi kết nối MQTT.' }];
}
let giay = Number(flow.get('feedDurationS') ?? 1.5);`);

    const online = flows.find(node => node.id === '1d2f00000000e203');
    online.func = `const online = msg.payload?.online === true;
flow.set('wokwiOnline', online);
return [{ payload: online ? 'Online' : 'Offline' }, online ? null : { reset: true }];`;
    online.outputs = 2;
    online.wires.push(['1d2f00000000e004']);

    const timeout = flows.find(node => node.id === '1d2f00000000e004');
    timeout.name = 'Chờ xác nhận 15 s';
    timeout.duration = '15';
}
