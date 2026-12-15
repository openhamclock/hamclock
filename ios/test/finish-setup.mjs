// Finish HamClock's first Setup as its live page does: type a call sign, then Enter, which is Done.
// For .github/workflows/ios.yml; needs Node 22.
const ws = new WebSocket('ws://127.0.0.1:8081/live-ws')
ws.onerror = () => { console.error('no connection to HamClock'); process.exit(1) }
ws.onopen = async () => {
    for (const key of [...'N0CALL', 'Enter']) {
        ws.send(`set_char?char=${key}&mod=`)
        await new Promise(r => setTimeout(r, 1000))
    }
    process.exit(0)
}
