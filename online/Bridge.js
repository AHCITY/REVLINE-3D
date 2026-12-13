// This script runs in a dedicated WebView, with no external pages or scripts.
function driveLink(host, code, localPort) {
    'use strict';
    const post = line => chrome.webview.postMessage(line);
    let last = null;
    const status = value => { if (value !== last) { post('=' + value); last = value; } };
    const room = 'revline17-' + code;
    const uuid = Array.from(crypto.getRandomValues(new Uint32Array(4)), n => n.toString(16).padStart(8,'0')).join('');
    const options = localPort ? {
        host:'127.0.0.1', port:localPort, secure:false, config:{iceServers:[]}
    } : {secure:true};
    const peers = new Map(), known = new Map();
    let next = 2, retryAt=0, signalingRetry=0, opened=false, fatal=false;
    let progressAt=Date.now(), dialed=false;
    // PeerJS only exposes ordering. Revline already repeats critical state,
    // so don't retransmit stale snapshots on this isolated page's channel.
    const makeChannel=RTCPeerConnection.prototype.createDataChannel;
    RTCPeerConnection.prototype.createDataChannel=function(label,opts) {
        if (opts && opts.ordered===false) opts={...opts,maxRetransmits:0};
        return makeChannel.call(this,label,opts);
    };
    const peer = new Peer(host ? room : 'rv-client-'+uuid, options);
    const fail = message => {
        if (fatal) return;
        fatal=true;
        status('!'+message);
        peer.destroy();
    };
    const hex = Array.from({length:256},(_,i) => i.toString(16).padStart(2,'0'));
    function attach(conn) {
        if (!conn || conn.serialization !== 'raw' || peers.size >= 8 ||
            (host && !/^rv-client-[0-9a-f]{32}$/.test(conn.peer))) {
            if (conn) conn.close();
            return;
        }
        let id=1;
        if (host) {
            id=known.get(conn.peer);
            if (!id) {
                id=next++;
                if (known.size>=64) known.delete(known.keys().next().value);
                known.set(conn.peer,id);
            }
        }
        const old=peers.get(id);
        const state={conn,last:Date.now(),tokens:180,stamp:Date.now()};
        peers.set(id,state);
        if (old) old.conn.close();
        function lost() {
            if (peers.get(id)!==state) return;
            peers.delete(id);
            if (!host && !fatal) {
                if (last==='') progressAt=Date.now();
                status('Reconnecting to room');
                retryAt=Date.now()+850;
            }
        }
        conn.on('open', () => {
            state.last=Date.now();
            if (!host) { opened=true; status(''); }
        });
        conn.on('close',lost);
        conn.on('error', () => { lost(); conn.close(); });
        conn.on('data', data => {
            if (peers.get(id)!==state || !(data instanceof ArrayBuffer) ||
                data.byteLength===0 || data.byteLength>1400) return;
            const now=Date.now();
            state.tokens=Math.min(180,state.tokens+Math.max(0,now-state.stamp)*0.12);
            state.stamp=now;
            if (state.tokens<1) return;
            --state.tokens;
            state.last=now;
            let msg='<'+id+' ';
            for (const v of new Uint8Array(data)) msg+=hex[v];
            post(msg);
        });
    }
    function dial() {
        if (host || peers.has(1) || !peer.open || fatal || Date.now()<retryAt) return;
        status(dialed?'Retrying room':'Connecting to driver');
        dialed=true;
        retryAt=Date.now()+1600;
        attach(peer.connect(room,{serialization:'raw',reliable:false}));
    }
    peer.on('connection', conn => { if (host) attach(conn); else conn.close(); });
    peer.on('call', call => call.close());
    peer.on('open', () => {
        if (host) { opened=true; status(''); }
        else dial();
    });
    peer.on('error', err => {
        if (fatal) return;
        if (err.type==='unavailable-id') return fail('Room code in use');
        if (err.type==='peer-unavailable' && !host) {
            const state=peers.get(1);
            if (state && !state.conn.open) { peers.delete(1); state.conn.close(); }
            status('Finding room');
            retryAt=Date.now()+1500;
        } else if (peer.destroyed || err.type==='browser-incompatible') fail('Online service unavailable');
    });
    peer.on('disconnected', () => { signalingRetry=Date.now()+900; });
    chrome.webview.addEventListener('message', ({data}) => {
        const i=data.indexOf(' ');
        const state=peers.get(Number(data.slice(0,i)));
        if (!state || !state.conn.open || state.conn.dataChannel.bufferedAmount>16384) return;
        const payload=new Uint8Array((data.length-i-1)/2);
        for (let k=0;k<payload.length;k++) payload[k]=parseInt(data.slice(i+1+2*k,i+3+2*k),16);
        state.conn.send(payload.buffer);
    });
    status('Contacting online service');
    setInterval(() => {
        if (fatal) return;
        const now=Date.now();
        if (peer.destroyed) return fail('Online service unavailable');
        if (peer.disconnected && now>=signalingRetry) {
            signalingRetry=now+2400;
            try { peer.reconnect(); } catch (_) { }
        }
        for (const [id,p] of peers) {
            if (now-p.last>(p.conn.open?7000:10500)) {
                if (!host && last==='') { progressAt=now; status('Reconnecting to room'); }
                peers.delete(id);
                p.conn.close();
            }
        }
        if ((!opened || (!host && last!=='')) && now-progressAt>22000)
            return fail(dialed?'Room unavailable or network blocked':'Online service unreachable');
        dial();
    },350);
}
