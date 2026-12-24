// Online play for the port: gamertags, the list of open rooms, and the rooms themselves, which pass the players' packets on.
//   /<key>/claim?tag=T&id=HEX   takes a gamertag for this PC ("ok", "taken", "bad")
//   /<key>/rooms                the open rooms (binary, see list())
//   /<key>/rooms?want=H         the same after a search (H: what is looked for) found nothing, and one byte more: 0 = make a room, 1 = somebody else is about to, look again
//   /<key>/room/<16 hex>        WebSocket: one room; messages below (little endian)
// Client:  1 hello  2 data frames  3 outside attributes  4 flags and the order of next hosts  5 kick  7 ping
// Server:  80 refused  81 room state  82 data frames  83 joined  84 left  85 new host  86 you were kicked  87 pong
// The game's side is recomp\rt\online.c.
const VER = 1, FULL = 0x20000000;
const okTag = t => /^[A-Za-z][A-Za-z0-9_-]{2,15}$/.test(t);
const text = (s, st = 200) => new Response(s, { status: st, headers: { "cache-control": "no-store" } });
const lobby = env => env.LOBBY.get(env.LOBBY.idFromName("main"));

// What one internet connection may do (the download is public, so its key is no protection). Far above what a house full of players needs.
const ASKS = 300, NEWTAGS = 10, ROOMS = 4, MSGS = 1000, BYTES = 2000000;      // requests a minute, new gamertags a day, open rooms at once; packets and bytes a second in a room
const who = q => { const a = q.headers.get("cf-connecting-ip") || "?"; if (!a.includes(":")) return a; const [l, r] = a.split("::"), x = l ? l.split(":") : [], y = r ? r.split(":") : []; while (r !== undefined && x.length + y.length < 8) x.push("0"); return [...x, ...y].slice(0, 4).map(z => z.replace(/^0+(?=.)/, "")).join(":"); };      // IPv6: a connection owns the first half
class Gate {      // counts per connection and minute
  constructor(max) { this.max = max; this.m = new Map(); this.t = 0; }
  ok(ip) { const t = Math.floor(Date.now() / 60000); if (t !== this.t) { this.t = t; this.m.clear(); } const n = (this.m.get(ip) || 0) + 1; this.m.set(ip, n); return n <= this.max; }
}
const front = new Gate(ASKS);

export default { async fetch(q, env) {
  const u = new URL(q.url), [, key, what, name, more] = u.pathname.split("/");
  if (!env.KEY || key !== env.KEY || more !== undefined) return text("not found", 404);
  const ip = who(q); if (!front.ok(ip)) return text("slow down", 429);
  if (what === "claim" || what === "rooms") return lobby(env).fetch(new Request("https://lobby/" + what + u.search, { headers: { "x-ip": ip } }));
  if (what === "room" && /^[0-9a-f]{16}$/.test(name || "")) {
    if (q.headers.get("Upgrade") !== "websocket") return text("websocket only", 426);
    return env.ROOM.get(env.ROOM.idFromName(name)).fetch(new Request("https://room/" + name, q));
  }
  return text("not found", 404);
} };

class Out {      // builds a message
  constructor(n = 512) { this.b = new Uint8Array(n); this.v = new DataView(this.b.buffer); this.n = 0; }
  need(k) { if (this.n + k <= this.b.length) return; const o = new Uint8Array(Math.max(this.b.length * 2, this.n + k)); o.set(this.b.subarray(0, this.n)); this.b = o; this.v = new DataView(o.buffer); }
  u8(x) { this.need(1); this.b[this.n++] = x; return this; }
  u16(x) { this.need(2); this.v.setUint16(this.n, x, true); this.n += 2; return this; }
  u32(x) { this.need(4); this.v.setUint32(this.n, x >>> 0, true); this.n += 4; return this; }
  raw(a) { this.need(a.length); this.b.set(a, this.n); this.n += a.length; return this; }
  tag(s) { const a = new Uint8Array(16); for (let i = 0; i < s.length && i < 16; i++) a[i] = s.charCodeAt(i); return this.raw(a); }
  get done() { return this.b.slice(0, this.n); }
}
class In {      // reads one
  constructor(a) { this.b = new Uint8Array(a); this.v = new DataView(this.b.buffer, this.b.byteOffset, this.b.length); this.n = 0; }
  u8() { return this.v.getUint8(this.n++); }
  u16() { this.n += 2; return this.v.getUint16(this.n - 2, true); }
  u32() { this.n += 4; return this.v.getUint32(this.n - 4, true); }
  raw(k) { if (this.n + k > this.b.length) throw new Error("short"); this.n += k; return this.b.slice(this.n - k, this.n); }
  tag() { let s = ""; for (const c of this.raw(16)) { if (!c) break; s += String.fromCharCode(c); } return s; }
}
const hex = a => [...a].map(x => x.toString(16).padStart(2, "0")).join("");
const unhex = s => Uint8Array.from(s.match(/../g) || [], x => parseInt(x, 16));

// Gamertags (kept for good) and the open rooms (told again by each room every 10 s; forgotten after 35 s)
export class Lobby {
  constructor(state) { this.s = state.storage; this.rooms = new Map(); this.turns = new Map(); this.gate = new Gate(ASKS); this.made = new Map(); }
  async fetch(q) {
    const u = new URL(q.url), what = u.pathname.slice(1), ip = q.headers.get("x-ip") || "?", make = u.searchParams.get("make");
    if ((what === "claim" || what === "rooms") && !this.gate.ok(ip)) return text("slow down", 429);
    if (what === "claim") {
      const tag = u.searchParams.get("tag") || "", id = (u.searchParams.get("id") || "").toLowerCase();
      if (!okTag(tag) || !/^[0-9a-f]{32}$/.test(id)) return text("bad");
      const k = "tag:" + tag.toLowerCase(), h = hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(id))));
      const had = await this.s.get(k); if (had && had !== h) return text("taken");
      if (!had && !await this.newTag(ip)) return text("later");
      if (!had) { const old = await this.s.get("pc:" + h); if (old) await this.s.delete(old); await this.s.put({ [k]: h, ["pc:" + h]: k }); }      // one name per PC: the old one is free again
      if (q.headers.get("x-room") && make) {      // a room is being made: not more than ROOMS open ones from one connection
        const now = Date.now(); let n = 0; for (const [k, m] of this.made) if (now - m.at > 35000 && !this.rooms.has(k)) this.made.delete(k); else if (m.ip === ip && k !== make) n++;
        if (n >= ROOMS) return text("rooms"); this.made.set(make, { ip, at: now });
      }
      return text("ok");
    }
    if (what === "tell") { const r = await q.json(); if (r.gone) this.rooms.delete(r.name), this.made.delete(r.name); else this.rooms.set(r.name, { ...r, at: Date.now() }); return text("ok"); }
    if (what === "rooms") return new Response(this.list(u.searchParams.get("want")), { headers: { "cache-control": "no-store", "content-type": "application/octet-stream" } });
    return text("not found", 404);
  }
  async newTag(ip) {      // new names per connection and day; kept as a hash that means nothing the next day
    const d = "new:" + Math.floor(Date.now() / 86400000), k = d + ":" + hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(d + ip)))).slice(0, 24);
    if (this.day !== d) { this.day = d; for (const o of (await this.s.list({ prefix: "new:" })).keys()) if (!o.startsWith(d + ":")) await this.s.delete(o); }
    const n = (await this.s.get(k)) || 0; if (n >= NEWTAGS) return false; await this.s.put(k, n + 1); return true;
  }
  list(want) {      // [count u16] then per room: id 8 bytes (low first), max, players, flags u32, host's tag, attributes
    const now = Date.now(), o = new Out(4096); for (const [k, r] of this.rooms) if (now - r.at > 35000) this.rooms.delete(k);
    const l = [...this.rooms.values()].slice(0, 200); o.u16(l.length);
    for (const r of l) { o.raw(unhex(r.name).reverse()).u8(r.max).u8(r.cur).u32(r.flag).tag(r.owner).raw(unhex(r.attr)); }
    if (want) {      // two who search at the same moment would each make a room and never meet: the first is told to make it, the others wait for it (4 s)
      for (const [k, t] of this.turns) if (now - t > 4000) this.turns.delete(k); const w = want.slice(0, 16); if (this.turns.has(w)) o.u8(1); else { if (this.turns.size < 1000) this.turns.set(w, now); o.u8(0); } }
    return o.done;
  }
}

// One room: up to 8 players
export class Room {
  constructor(state, env) { this.env = env; this.p = new Map(); this.gen = 0; this.owner = 0; this.max = 8; this.flag = 0; this.ints = new Map(); this.bin = new Uint8Array(0); this.order = []; this.timer = 0; }
  async fetch(q) {
    this.name = new URL(q.url).pathname.slice(1); const pair = new WebSocketPair(), ws = pair[1]; ws.accept();
    const c = { ws, id: 0, tag: "", seen: Date.now(), ip: who(q), sec: 0, n: 0, b: 0 }; setTimeout(() => { if (!c.id) try { ws.close(1000); } catch { } }, 15000);      // who never says hello is let go
    let line = Promise.resolve();      // one message after the other: hello waits for the gamertag check
    ws.addEventListener("message", e => { c.seen = Date.now(); if (!this.pace(c, e.data)) return; if (c.id && typeof e.data !== "string") { try { this.msg(c, e.data); } catch { this.drop(c, 1); } } else line = line.then(() => this.hello(c, e.data)).catch(() => { try { ws.close(1002); } catch {} }); });
    const end = () => this.drop(c, 0); ws.addEventListener("close", end); ws.addEventListener("error", end);
    return new Response(null, { status: 101, webSocket: pair[0] });
  }
  pace(c, d) { const t = Math.floor(Date.now() / 1000); if (t !== c.sec) c.sec = t, c.n = c.b = 0; c.n++; c.b += d.byteLength || d.length || 0; return c.n <= MSGS && c.b <= BYTES; }
  send(c, o) { try { c.ws.send(o.done || o); } catch { } }
  all(o, not) { const d = o.done; for (const c of this.p.values()) if (c !== not) this.send(c, d); }
  no(c, code) { this.send(c, new Out(4).u8(0x80).u8(code)); try { c.ws.close(1000); } catch { } }
  attr(i) { const n = i.u8(); for (let k = 0; k < n; k++) { const id = i.u16(); this.ints.set(id, i.u32()); } if (this.ints.size > 100) throw new Error("many"); const l = i.u16(); if (l > 256) throw new Error("long"); if (l) this.bin = i.raw(l); }
  putAttr(o) { o.u8(this.ints.size); for (const [k, v] of this.ints) o.u16(k).u32(v); return o.u16(this.bin.length).raw(this.bin); }
  mem(o, c) { return o.u16(c.id).u8(0).tag(c.tag).u32(c.join); }
  async hello(c, data) {
    if (typeof data === "string" || c.id) return; const i = new In(data); if (i.u8() !== 1) throw new Error("hello"); if (i.u8() !== VER) return this.no(c, 4);
    const tag = i.tag(), id = hex(i.raw(16)), create = i.u8(), max = i.u8(), flag = i.u32();
    const yes = await (await lobby(this.env).fetch(`https://lobby/claim?tag=${encodeURIComponent(tag)}&id=${id}${create ? "&make=" + this.name : ""}`, { headers: { "x-ip": c.ip, "x-room": "1" } })).text();
    if (yes !== "ok") return this.no(c, yes === "rooms" ? 2 : 3);
    if (create) { if (this.p.size) return this.no(c, 2); this.max = Math.min(8, Math.max(1, max)); this.flag = flag & ~FULL; this.ints = new Map(); this.bin = new Uint8Array(0); this.order = []; this.attr(i); }
    else { if (!this.p.size) return this.no(c, 2); if (this.p.size >= this.max) return this.no(c, 1); if (this.flag & 0x40000000) return this.no(c, 2); }
    for (const o of [...this.p.values()]) if (o.tag.toLowerCase() === tag.toLowerCase()) { try { o.ws.close(1000); } catch { } this.drop(o, 0); }      // the same player again: the old connection is dead
    let slot = 0; while (this.p.has(slot)) slot++;
    this.gen = (this.gen + 1) & 15; c.id = (slot + 1) << 4 | this.gen; c.tag = tag; c.join = Math.floor(Date.now() / 1000); c.slot = slot; if (create || !this.p.size) this.owner = c.id;
    const j = this.mem(new Out(64).u8(0x83), c); this.all(j); this.p.set(slot, c);
    const o = new Out(512).u8(0x81).u16(c.id).u16(this.owner).u8(this.max).u32(this.flag).u8(this.p.size); for (const m of this.p.values()) this.mem(o, m); this.send(c, o);
    this.tell(); if (!this.timer) this.timer = setInterval(() => this.tick(), 10000);
  }
  tick() { const now = Date.now(); for (const c of [...this.p.values()]) if (now - c.seen > 20000) { try { c.ws.close(1000); } catch { } this.drop(c, 0); } if (this.p.size) this.tell(); }
  tell() {
    const h = [...this.p.values()].find(c => c.id === this.owner); const r = this.p.size ? { name: this.name, max: this.max, cur: this.p.size, flag: (this.flag | (this.p.size >= this.max ? FULL : 0)) >>> 0, owner: h ? h.tag : "", attr: hex(this.putAttr(new Out(300)).done) } : { name: this.name, gone: 1 };
    lobby(this.env).fetch("https://lobby/tell", { method: "POST", body: JSON.stringify(r) }).catch(() => { });
  }
  drop(c, cause) {
    if (!c.id || this.p.get(c.slot) !== c) return; this.p.delete(c.slot); this.all(new Out(8).u8(0x84).u16(c.id).u8(cause)); const was = c.id; c.id = 0;
    if (this.p.size && this.owner === was) { const l = [...this.p.values()].sort((a, b) => a.join - b.join); this.owner = (this.order.map(x => l.find(m => m.id === x)).find(x => x) || l[0]).id; this.all(new Out(8).u8(0x85).u16(was).u16(this.owner)); }
    if (!this.p.size && this.timer) { clearInterval(this.timer); this.timer = 0; } this.tell();
  }
  msg(c, data) {
    const i = new In(data), t = i.u8();
    if (t === 2) {      // frames: slot, kind, port u16, length u16, bytes. Sorted by receiver, one message each
      const to = new Map(); while (i.n + 6 <= i.b.length) { const at = i.n, slot = i.u8(); i.n += 3; const l = i.u16(); if (i.n + l > i.b.length) throw new Error("short"); i.n += l; const d = this.p.get(slot); if (!d || d === c) continue;
        let o = to.get(d); if (!o) to.set(d, o = new Out(data.byteLength + 1).u8(0x82)); const s = o.n; o.raw(i.b.subarray(at, i.n)); o.b[s] = c.slot; }
      for (const [d, o] of to) this.send(d, o); return;
    }
    if (t === 7) { const o = new Out(16).u8(0x87).raw(i.b.subarray(1, 9)); this.send(c, o); return; }
    if (c.id !== this.owner) return;      // the rest is the host's
    if (t === 3) { this.attr(i); this.tell(); }
    else if (t === 4) { const f = i.u32(), v = i.u32(), n = i.u8(); this.flag = ((this.flag & ~f) | (v & f)) >>> 0; const l = []; for (let k = 0; k < n; k++) l.push(i.u16()); if (n) this.order = l; this.tell(); }
    else if (t === 5) { const id = i.u16(), d = [...this.p.values()].find(m => m.id === id); if (d && d !== c) { this.send(d, new Out(4).u8(0x86)); this.drop(d, 1); setTimeout(() => { try { d.ws.close(1000); } catch { } }, 500); } }
  }
}
