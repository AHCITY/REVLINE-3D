// Standalone user approval. No mod supplies a URL, a token or executable code.
import fs from 'node:fs'
import path from 'node:path'
import os from 'node:os'
import { setTimeout as sleep } from 'node:timers/promises'
import assert from 'node:assert/strict'

function endpoint(value) {
    const url = new URL(value)
    if (url.protocol !== 'https:' || url.username || url.password || url.hash)
        throw Error('Use a trusted HTTPS URL without embedded credentials.')
    return url
}
function display(body, field) {
    let result = JSON.parse(body)
    for (const key of field.split('.')) {
        if (!result || !Object.hasOwn(result, key)) return 'NO DATA'
        result = result[key]
    }
    if (!['number','string','boolean'].includes(typeof result)) return 'NO DATA'
    return String(result).toUpperCase().replace(/[^A-Z0-9 ]/g,' ').trim().slice(0,16) || 'NO DATA'
}
async function poll(url, field, token) {
    const headers = { Accept:'application/json' }
    if (token) headers.Authorization = 'Bearer ' + token
    const res = await fetch(url,{headers,redirect:'error',signal:AbortSignal.timeout(8000)})
    if (res.status !== 200) {
        await res.body?.cancel()
        return res.status === 204 ? 'NO DATA' : 'HTTP ' + res.status
    }
    let size=0, chunks=[]
    for await (const chunk of res.body) {
        if ((size+=chunk.length)>65536) throw Error('Response too large')
        chunks.push(chunk)
    }
    return display(Buffer.concat(chunks).toString('utf8'),field)
}
const [id,address,field='text',root] = process.argv.slice(2)
if (id === '--test') {
    assert.throws(() => endpoint('http://example.org'))
    assert.throws(() => endpoint('https://a:b@example.org'))
    assert.equal(display('{"item":{"name":"Signal!"}}','item.name'),'SIGNAL')
    assert.equal(display('{}','constructor'),'NO DATA')
    assert.equal(display('{"text":"abcdefghijklmnopqrst"}','text'),'ABCDEFGHIJKLMNOP')
    console.log('Panel checks passed')
} else {
    if (!/^[a-z0-9][a-z0-9._-]{0,63}$/.test(id || '') || !address)
        throw Error('Usage: node SmartPanel.mjs MOD_ID HTTPS_URL JSON_FIELD [REVLINE_DATA_ROOT]')
    const url = endpoint(address)
    if (process.env.REVLINE_PANEL_TOKEN && process.env.REVLINE_PANEL_ORIGIN !== url.origin)
        throw Error('Set REVLINE_PANEL_ORIGIN to the exact trusted HTTPS origin for this token.')
    const base = process.platform === 'win32' ? path.join(os.homedir(),'Documents','Revline')
        : path.join(process.env.XDG_DATA_HOME || path.join(os.homedir(),'.local','share'),'revline')
    const dir = path.join(root || base,'Panels')
    fs.mkdirSync(dir,{recursive:true,mode:0o700})
    if (fs.lstatSync(dir).isSymbolicLink()) throw Error('Linked panels folder refused')
    const file = path.join(dir,id+'.txt')
    const tmp = file + '.' + process.pid
    console.log('Approving',url.origin,'for',id,'until Ctrl+C.')
    while (true) {
        const message = await poll(url,field,process.env.REVLINE_PANEL_TOKEN).catch(() => 'OFFLINE')
        fs.writeFileSync(tmp,message,{flag:'wx',mode:0o600})
        fs.renameSync(tmp,file)
        await sleep(15000)
    }
}
