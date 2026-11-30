import { SMTPServer } from 'smtp-server';
import { simpleParser } from 'mailparser';

export function installLocalServices(app, record) {
    const events = [];
    app.post('/rest/v1/feeder_events', (req, res) => {
        const { event, level, duration_ms } = req.body ?? {};
        if (event !== 'level' && event !== 'feed') return res.sendStatus(400);
        const row = { created_at: new Date().toISOString(), event, level, duration_ms };
        events.unshift(row);
        record('storage', row);
        res.status(201).end();
    });
    app.get('/rest/v1/feeder_events', (req, res) => {
        const { event, created_at: since, order, limit, select } = req.query;
        let rows = events.filter(row => (!event || event === `eq.${row.event}`)
            && (!since || row.created_at >= since.slice(4)));
        if (order === 'created_at.asc') rows.reverse();
        if (limit) rows = rows.slice(0, Number(limit));
        if (select) rows = rows.map(row => Object.fromEntries(select.split(',').map(key => [key, row[key]])));
        res.json(rows);
    });
    app.post('/ntfy', (req, res) => {
        record('ntfy', req.body);
        res.json({ event: 'message' });
    });
    app.post(/^\/v1beta\/models\/.+:generateContent$/, (req, res) => {
        const content = req.body?.contents?.[0]?.parts?.[0]?.text ?? '';
        const facts = content.split(/\n|\\n/).slice(1, 5);
        const text = ['Dữ liệu từ hộp cho ăn (phản hồi thử):', ...facts].join('\n');
        record('chat', { text });
        res.json({ candidates: [{ content: { parts: [{ text }] } }] });
    });

    return new SMTPServer({
        disabledCommands: ['AUTH', 'STARTTLS'],
        authOptional: true,
        onData(stream, session, done) {
            simpleParser(stream).then(mail => {
                record('email', { subject: mail.subject, text: mail.text });
                done();
            }).catch(done);
        },
    });
}
