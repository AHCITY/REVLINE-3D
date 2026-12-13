// QA-only signaling fixture. Run with ws 8.x installed, never bundled with Revline.
const WebSocket = require('ws');
const port=Number(process.argv[2] || 19502);
const peers = new Map();
const server = new WebSocket.Server({host:'127.0.0.1',port,maxPayload:65536});
server.on('connection',(ws, req) => {
    const id = new URL(req.url, 'http://127.0.0.1').searchParams.get('id');
    if (peers.has(id)) {ws.send('{"type":"ID-TAKEN"}');return;}
    peers.set(id,ws);
    ws.send('{"type":"OPEN"}');
    ws.on('close',()=>peers.delete(id));
    ws.on('message',raw=>{
        let value;
        try {value=JSON.parse(raw);} catch {return;}
        if (!['OFFER','ANSWER','CANDIDATE','LEAVE'].includes(value.type)) return;
        const dst=peers.get(value.dst);
        if (dst) dst.send(JSON.stringify({...value,src:id}));
        else if (value.type==='OFFER') ws.send(JSON.stringify({type:'EXPIRE',src:value.dst}));
    });
});
