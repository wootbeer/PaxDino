// Checks worker.js: node tools/matchmaker/test.mjs [another worker.js]
// Its Durable Objects are stand-ins kept in memory and the clock is a fake
// one, so nothing goes over the network and nothing has to be waited for.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";

const file = process.argv[2] ?? new URL("./worker.js", import.meta.url);
// Imported by its text: a .js file on its own isn't always taken as a module.
const source = await readFile(file, "utf8");
const worker = await import("data:text/javascript;base64," + Buffer.from(source).toString("base64"));

globalThis.fetch = () => { throw new Error("the worker tried to use the network"); };

let now = 1_800_000_000_000;
Date.now = () => now;

class Storage {
  values = new Map();
  alarm = null;
  async get(key) { return structuredClone(this.values.get(key)); }
  async put(key, value) { this.values.set(key, structuredClone(value)); }
  async delete(key) { return this.values.delete(key); }
  async deleteAll() { this.values.clear(); }
  async list({ prefix = "" } = {}) {
    return new Map([...this.values].filter(([key]) => key.startsWith(prefix)).map(([key, v]) => [key, structuredClone(v)]));
  }
  async setAlarm(time) { this.alarm = time; }
}

class Namespace {
  objects = new Map();
  constructor(type, env) { this.type = type; this.env = env; }
  idFromName(name) { return name; }
  get(id) {
    if (!this.objects.has(id)) {
      const storage = new Storage();
      this.objects.set(id, { storage, object: new this.type({ storage }, this.env) });
    }
    const { object } = this.objects.get(id);
    return { fetch: (url) => object.fetch(new Request(url)) };
  }
}

// A worker with nothing hosted yet.
function server() {
  const env = {};
  env.GAMES = new Namespace(worker.Game, env);
  env.LOBBIES = new Namespace(worker.Directory, env);
  const ask = async (route, params, from) => {
    const url = "https://match.example" + route + "?" + new URLSearchParams(params);
    const answer = await worker.default.fetch(new Request(url, { headers: { "cf-connecting-ip": from } }), env);
    return { status: answer.status, body: await answer.text() };
  };
  return {
    ask,
    async host(from, params = {}) {
      const answer = await ask("/host", { addr: "-", local: "-", v: "build1", ...params }, from);
      assert.equal(answer.status, 200, answer.body);
      const [code, token] = answer.body.split(" ");
      return { code, token };
    },
    join: (code, from, params = {}) => ask("/join", { code, addr: "-", local: "-", v: "build1", ...params }, from),
    async listed(v = "build1") {
      const { body } = await ask("/list", { v }, "203.0.113.200");
      return body ? body.split("\n") : [];
    },
    async advance(ms) {
      now += ms;
      for (const { storage, object } of env.GAMES.objects.values()) {
        if (storage.alarm !== null && storage.alarm <= now) {
          storage.alarm = null;
          await object.alarm();
        }
      }
    },
  };
}

// How many of `addresses` each hosting a public game get listed.
async function listedFrom(addresses) {
  const s = server();
  for (const from of addresses) await s.host(from, { public: "1", name: "Game" });
  return (await s.listed()).length;
}

// The address a joiner is given for a host at `from` saying it's at `addr`,
// and the one the host is given for a joiner doing the same.
async function passedOn(from, addr) {
  const s = server();
  const host = await s.host(from, { addr });
  const toJoiner = (await s.join(host.code, "203.0.113.9")).body.split(" ")[0];
  const other = await s.host("203.0.113.9");
  await s.join(other.code, from, { addr });
  const toHost = (await s.ask("/poll", other, "203.0.113.9")).body.split(" ")[0];
  assert.equal(toJoiner, toHost, "/host and /join differ");
  return toJoiner;
}

const eight = [1, 2, 3, 4, 5, 6, 7, 8];
const tests = {
  "host, list, poll, join and close": async () => {
    const s = server();
    const host = await s.host("203.0.113.1", { addr: "203.0.113.1:40000", local: "192.168.1.5:41000", public: "1", name: "Bob's <game>" });
    assert.deepEqual(await s.listed(), [host.code + "\t1\tBob's game"]);
    assert.deepEqual(await s.listed("build2"), []);
    assert.equal((await s.ask("/poll", host, "203.0.113.1")).body, "waiting");
    assert.deepEqual(await s.join(host.code.toLowerCase(), "203.0.113.2", { addr: "203.0.113.2:50000", local: "10.0.0.2:51000" }),
      { status: 200, body: "203.0.113.1:40000 192.168.1.5:41000 203.0.113.1:41000" });
    assert.equal((await s.ask("/poll", { ...host, players: "2" }, "203.0.113.1")).body, "203.0.113.2:50000 10.0.0.2:51000 203.0.113.2:51000");
    assert.deepEqual(await s.listed(), [host.code + "\t2\tBob's game"]);
    assert.equal((await s.ask("/close", host, "203.0.113.1")).body, "closed");
    assert.deepEqual(await s.listed(), []);
    assert.equal((await s.join(host.code, "203.0.113.2")).status, 404);
  },
  "a wrong token gets 404": async () => {
    const s = server();
    const { code } = await s.host("203.0.113.1");
    for (const route of ["/poll", "/close"]) {
      assert.equal((await s.ask(route, { code, token: "WRONG" }, "203.0.113.1")).status, 404);
    }
    assert.equal((await s.join(code, "203.0.113.2")).status, 200);
  },
  "a different build gets 409 version": async () => {
    const s = server();
    const { code } = await s.host("203.0.113.1", { vn: "0.1.13" });
    assert.deepEqual(await s.join(code, "203.0.113.2", { v: "build2" }), { status: 409, body: "version 0.1.13" });
  },
  "a full game gets 409 full": async () => {
    const s = server();
    const { code } = await s.host("203.0.113.1");
    for (const n of [2, 3, 4]) assert.equal((await s.join(code, "203.0.113." + n, { local: "10.0.0.2:4000" + n })).status, 200);
    assert.deepEqual(await s.join(code, "203.0.113.5", { local: "10.0.0.2:40005" }), { status: 409, body: "full" });
    assert.equal((await s.join(code, "203.0.113.4", { local: "10.0.0.2:40004" })).status, 200, "one already in may ask again");
  },
  "a listing goes 30 seconds after the last poll, a game after 15 minutes": async () => {
    const s = server();
    const host = await s.host("203.0.113.1", { public: "1" });
    await s.advance(20_000);
    await s.ask("/poll", { ...host, players: "1" }, "203.0.113.1");
    await s.advance(20_000);
    assert.equal((await s.listed()).length, 1);
    await s.advance(11_000);
    assert.equal((await s.listed()).length, 0);
    await s.advance(15 * 60_000);
    assert.equal((await s.join(host.code, "203.0.113.2")).status, 404);
  },
  "IPv4: only the caller's own address is passed on": async () => {
    assert.equal(await passedOn("203.0.113.1", "203.0.113.1:40000"), "203.0.113.1:40000");
    assert.equal(await passedOn("203.0.113.1", "5.5.5.5:40000"), "-");
  },
  "5 public games from one IPv4 address: 3 listed": async () => {
    assert.equal(await listedFrom(Array(5).fill("203.0.113.1")), 3);
  },
  "the limit is over after 10 minutes": async () => {
    const s = server();
    for (let i = 0; i < 4; i++) await s.host("203.0.113.1", { public: "1" });
    await s.advance(10 * 60_000);
    assert.equal((await s.listed()).length, 0);
    await s.host("203.0.113.1", { public: "1" });
    assert.equal((await s.listed()).length, 1);
  },
  "8 public games from 8 IPv6 networks: 8 listed": async () => {
    assert.equal(await listedFrom(eight.map((n) => `2001:db8:0:${n}::1`)), 8);
  },
  "8 public games from one IPv6 network: 3 listed": async () => {
    assert.equal(await listedFrom(eight.map((n) => `2001:db8:0:1::${n}`)), 3);
  },
  "one IPv6 network however it's written: 3 listed": async () => {
    assert.equal(await listedFrom(["2001:db8::1", "2001:DB8:0:0::2", "2001:0db8:0000:0000:1:2:3:4", "2001:db8:0:0:5:6:7:8", "2001:db8::9:9"]), 3);
  },
  "IPv6: a possible address is passed on": async () => {
    assert.equal(await passedOn("2001:db8::1", "5.5.5.5:40000"), "5.5.5.5:40000");
    assert.equal(await passedOn("2001:db8::1", "-"), "-");
  },
};
for (const addr of ["5.5.5.5:53", "127.0.0.1:40000", "10.0.0.1:40000", "169.254.1.1:40000", "224.0.0.1:40000", "0.0.0.0:40000"]) {
  tests["IPv6: " + addr + " is dropped"] = async () => assert.equal(await passedOn("2001:db8::1", addr), "-");
}

let failed = 0;
for (const [name, run] of Object.entries(tests)) {
  try {
    await run();
    console.log("ok    " + name);
  } catch (e) {
    failed++;
    console.log("FAIL  " + name + ": " + String(e.message).replace(/\s*\n\s*/g, " "));
  }
}
console.log(failed ? `${failed} of ${Object.keys(tests).length} failed` : `all ${Object.keys(tests).length} passed`);
process.exitCode = failed ? 1 : 0;
