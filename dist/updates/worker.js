// The port's update server: /<key>/latest.txt ("version sha256 size") and /<key>/ResistanceRecomp.zip. The key (secret KEY) is in the installer's update.txt.
export default { async fetch(q, env) {
  const [, key, name, more] = new URL(q.url).pathname.split("/");
  if (q.method !== "GET" || more !== undefined || !env.KEY || key !== env.KEY || !["latest.txt", "ResistanceRecomp.zip"].includes(name)) return new Response("not found", { status: 404 });
  const r = await env.ASSETS.fetch(new URL("/" + name, q.url)); const h = new Headers(r.headers); h.set("cache-control", "no-store"); return new Response(r.body, { status: r.status, headers: h });
} };
