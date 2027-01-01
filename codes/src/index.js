// Brings two games together by a short code, and then has nothing more to do with them: see ../lan/far.h.
// Every request is a POST with words on lines, and so is every answer. A code is one object, which forgets everything a minute after
// its host was last heard of.
import { DurableObject } from "cloudflare:workers";

const LETTERS = "BCDFGHJKLMNPQRSTVWXZ", CODE = /^[BCDFGHJKLMNPQRSTVWXZ]{5}$/, GUESTS = 40;
const say = (text, status = 200) => new Response(text + "\n", { status });
const random = (n, of) => Array.from(crypto.getRandomValues(new Uint32Array(n)), (v) => of[v % of.length]).join("");
const secret = () => random(24, "0123456789abcdef");

export default {
    async fetch(request, env) {
        const what = new URL(request.url).pathname;
        if (request.method !== "POST" || !what.startsWith("/v1/")) return say("Boostline and Driftline ask here for join codes.", 404);
        const ip = request.headers.get("cf-connecting-ip") || "?";
        if (+request.headers.get("content-length") > 40000) return say("too long", 413);
        const text = await request.text();
        if (text.length > 40000) return say("too long", 413);
        const lines = text.split("\n").map((l) => l.trim()), first = lines[0].split(" ");
        // Few codes and few guesses for each home, so that nobody can try them all or use up the free allowance
        if ((what === "/v1/open" || what === "/v1/join") && !(await env.LIMIT.limit({ key: ip })).success) return say("slow down", 429);
        if (what === "/v1/open") {
            const [game, version] = first.map(Number);
            if (!Number.isInteger(game) || !Number.isInteger(version)) return say("what?", 400);
            for (let tries = 0; tries < 5; tries++) {
                const code = random(5, LETTERS), key = await env.ROOM.getByName(code).open(game, version);
                if (key) return say(`code ${code} ${key}`);
            }
            return say("try again", 503);
        }
        if (!CODE.test(first[0])) return say("no such code", 404);
        const room = env.ROOM.getByName(first[0]);
        const [status, answer] =
            what === "/v1/join" ? await room.join(+first[1], +first[2]) :
            what === "/v1/offer" ? await room.offer(first[1], +first[2], lines[1]) :
            what === "/v1/answer" ? await room.answer(first[1], +first[2]) :
            what === "/v1/poll" ? await room.poll(first[1], lines.slice(1)) :
            what === "/v1/close" ? await room.end(first[1]) : [404, "what?"];
        return say(answer, status);
    },
};

export class Room extends DurableObject {
    constructor(ctx, env) {
        super(ctx, env);
        this.heard = Date.now();
        ctx.blockConcurrencyWhile(async () => { this.is = await ctx.storage.get("is"); });
    }
    keep() { return this.ctx.storage.put("is", this.is); }
    async open(game, version) {
        if (this.is) return null;
        this.is = { game, version, key: secret(), last: 0, guests: {} };
        this.heard = Date.now();
        await this.keep();
        await this.ctx.storage.setAlarm(Date.now() + 60000);
        return this.is.key;
    }
    async alarm() {
        if (this.is && Date.now() - this.heard < 60000) return this.ctx.storage.setAlarm(Date.now() + 60000);
        this.is = undefined;
        await this.ctx.storage.deleteAll();
    }
    async join(game, version) {
        if (!this.is || this.is.game !== game) return [404, "no such code"];
        if (this.is.version !== version) return [409, "another version"];
        if (Object.keys(this.is.guests).length >= GUESTS) return [429, "too many"];
        const id = ++this.is.last, key = secret();
        this.is.guests[id] = { key, since: Date.now() };
        await this.keep();
        return [200, `id ${id} ${key}`];
    }
    guest(key, id) { const g = this.is?.guests[id]; return g && g.key === key ? g : null; }
    async offer(key, id, sdp) {
        const g = this.guest(key, id);
        if (!g) return [404, "no such code"];
        if (!sdp || sdp.length > 5000 || /\s/.test(sdp)) return [400, "what?"];
        g.offer = sdp;
        await this.keep();
        return [200, "ok"];
    }
    async answer(key, id) {
        const g = this.guest(key, id);
        if (!g) return [404, "no such code"];
        if (g.full) return [200, "full"];
        return [200, g.answer ? `answer ${g.answer}` : "wait"];
    }
    async poll(key, lines) {
        if (!this.is || key !== this.is.key) return [404, "no such code"];
        this.heard = Date.now();
        let changed = false;
        for (const l of lines) {
            const [what, id, sdp] = l.split(" "), g = this.is.guests[id];
            if (!g) continue;
            if (what === "answer" && sdp && sdp.length < 5000) { g.answer = sdp; changed = true; }
            if (what === "full") g.full = changed = true;
        }
        for (const id in this.is.guests) if (Date.now() - this.is.guests[id].since > 90000) { delete this.is.guests[id]; changed = true; }
        const waiting = Object.entries(this.is.guests).filter(([, g]) => g.offer && !g.answer && !g.full);
        if (waiting.length && !this.is.turn) { this.is.turn = await this.relay(); changed = true; }
        if (changed) await this.keep();
        const out = waiting.map(([id, g]) => `guest ${id} ${g.offer}`);
        if (out.length && this.is.turn !== "none") out.unshift(`turn ${this.is.turn}`);
        return [200, out.join("\n") || "nobody"];
    }
    async end(key) {
        if (!this.is || key !== this.is.key) return [404, "no such code"];
        this.is = undefined;
        await this.ctx.storage.deleteAll();
        await this.ctx.storage.deleteAlarm();
        return [200, "closed"];
    }
    // An address at the relay for this host. Without a key for it there is none, and only the direct way is tried
    async relay() {
        if (this.env.TURN_FIXED) return this.env.TURN_FIXED;  // for tests
        if (!this.env.TURN_KEY_ID || !this.env.TURN_KEY_API_TOKEN) return "none";
        try {
            const r = await fetch(`https://rtc.live.cloudflare.com/v1/turn/keys/${this.env.TURN_KEY_ID}/credentials/generate-ice-servers`, {
                method: "POST",
                headers: { Authorization: `Bearer ${this.env.TURN_KEY_API_TOKEN}`, "Content-Type": "application/json" },
                body: JSON.stringify({ ttl: 43200 }),
            });
            const s = (await r.json()).iceServers.find((i) => i.username);
            return `turn.cloudflare.com 3478 ${s.username} ${s.credential}`;
        } catch { return "none"; }
    }
}
