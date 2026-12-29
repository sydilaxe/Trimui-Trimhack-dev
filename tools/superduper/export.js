// Exports Super-duper NetHack's 3D models to plain triangles (README.md here).
// usage: node export.js SUPER_DUPER/game/web list.json OUT.sdm
const { chromium } = require("playwright");
const http = require("http"), fs = require("fs"), path = require("path"), zlib = require("zlib");
const [web, listFile, out] = process.argv.slice(2);
const TYPE = { ".js": "text/javascript", ".html": "text/html", ".css": "text/css", ".png": "image/png" };
const server = http.createServer((q, r) => {
  const u = decodeURIComponent(q.url.split("?")[0]), f = u === "/export.html" ? path.join(__dirname, "export.html") : path.join(web, path.normalize(u));
  fs.readFile(f, (e, d) => { r.writeHead(e ? 404 : 200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); r.end(d || ""); });
}).listen(0, "127.0.0.1", async () => {
  const b = await chromium.launch(), p = await b.newPage();
  p.on("pageerror", (e) => console.error("page:", e.message));
  try {
    await p.goto(`http://127.0.0.1:${server.address().port}/export.html?nomerge`);
    await p.waitForFunction("window.ready", null, { timeout: 60000 });
    const r = await p.evaluate("build(" + fs.readFileSync(listFile, "utf8") + ")");
    for (const e of r.errs) console.error("not exported:", e);
    fs.writeFileSync(out, zlib.gzipSync(Buffer.from(r.b64, "base64"), { level: 9 }));
    console.log(`${r.n} models, ${r.tris} triangles, ${fs.statSync(out).size} bytes`);
    if (r.errs.length) process.exitCode = 1;
  } finally { await b.close(); server.close(); }
});
