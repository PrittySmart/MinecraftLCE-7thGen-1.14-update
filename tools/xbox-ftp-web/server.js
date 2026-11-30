const express = require("express");
const ftp = require("basic-ftp");
const net = require("node:net");
const path = require("node:path");

const app = express();
const PORT = Number(process.env.PORT || 3000);
const HOST = process.env.HOST || "127.0.0.1";
const ALLOW_PUBLIC_FTP = process.env.ALLOW_PUBLIC_FTP === "1";

app.use(express.static(path.join(__dirname, "public")));

function privateIPv4(host) {
  if (net.isIP(host) !== 4) return false;
  const p = host.split(".").map(Number);
  return p[0] === 10 ||
    (p[0] === 172 && p[1] >= 16 && p[1] <= 31) ||
    (p[0] === 192 && p[1] === 168) ||
    p[0] === 127 ||
    (p[0] === 169 && p[1] === 254);
}

function credentials(req) {
  const host = String(req.headers["x-ftp-host"] || "").trim();
  const port = Number(req.headers["x-ftp-port"] || 21);
  const user = String(req.headers["x-ftp-user"] || "xbox");
  const password = String(req.headers["x-ftp-pass"] || "xbox");

  if (!host) throw new Error("FTP host is required.");
  if (!ALLOW_PUBLIC_FTP && !privateIPv4(host)) {
    throw new Error("Only private/local IPv4 addresses are allowed by default.");
  }
  if (!Number.isInteger(port) || port < 1 || port > 65535) {
    throw new Error("Invalid FTP port.");
  }
  return { host, port, user, password };
}

function remotePath(value, fallback = "/") {
  let p = String(value || fallback).replace(/\\/g, "/");
  if (!p.startsWith("/")) p = "/" + p;
  const parts = [];
  for (const part of p.split("/")) {
    if (!part || part === ".") continue;
    if (part === "..") parts.pop();
    else parts.push(part);
  }
  return "/" + parts.join("/");
}

async function withClient(req, work) {
  const client = new ftp.Client(15000);
  client.ftp.verbose = false;
  try {
    const c = credentials(req);
    await client.access({
      host: c.host,
      port: c.port,
      user: c.user,
      password: c.password,
      secure: false
    });
    return await work(client);
  } finally {
    client.close();
  }
}

app.get("/api/list", async (req, res) => {
  try {
    const dir = remotePath(req.query.path);
    const items = await withClient(req, c => c.list(dir));
    res.json({
      path: dir,
      items: items.map(i => ({
        name: i.name,
        type: i.isDirectory ? "dir" : i.isFile ? "file" : "other",
        size: i.size || 0,
        modifiedAt: i.modifiedAt || null
      }))
    });
  } catch (e) {
    res.status(400).json({ error: e.message });
  }
});

app.put("/api/upload", async (req, res) => {
  try {
    const target = remotePath(req.query.path, "/upload.bin");
    await withClient(req, c => c.uploadFrom(req, target));
    res.json({ ok: true, path: target });
  } catch (e) {
    res.status(400).json({ error: e.message });
  }
});

app.get("/api/download", async (req, res) => {
  try {
    const target = remotePath(req.query.path);
    const name = target.split("/").pop() || "download.bin";
    res.setHeader("Content-Disposition", `attachment; filename="${name.replace(/"/g, "")}"`);
    res.setHeader("Content-Type", "application/octet-stream");
    await withClient(req, c => c.downloadTo(res, target));
  } catch (e) {
    if (!res.headersSent) res.status(400).json({ error: e.message });
    else res.end();
  }
});

app.post("/api/mkdir", express.json(), async (req, res) => {
  try {
    const target = remotePath(req.body.path);
    await withClient(req, c => c.ensureDir(target));
    res.json({ ok: true });
  } catch (e) {
    res.status(400).json({ error: e.message });
  }
});

app.post("/api/rename", express.json(), async (req, res) => {
  try {
    const from = remotePath(req.body.from);
    const to = remotePath(req.body.to);
    await withClient(req, c => c.rename(from, to));
    res.json({ ok: true });
  } catch (e) {
    res.status(400).json({ error: e.message });
  }
});

app.delete("/api/item", async (req, res) => {
  try {
    const target = remotePath(req.query.path);
    const isDir = req.query.type === "dir";
    await withClient(req, c => isDir ? c.removeDir(target) : c.remove(target));
    res.json({ ok: true });
  } catch (e) {
    res.status(400).json({ error: e.message });
  }
});

app.get("/api/ping", async (req, res) => {
  try {
    await withClient(req, async () => {});
    res.json({ ok: true });
  } catch (e) {
    res.status(400).json({ error: e.message });
  }
});

app.listen(PORT, HOST, () => {
  console.log(`Xbox FTP Web: http://${HOST}:${PORT}`);
  console.log("Private/local FTP hosts only. Set ALLOW_PUBLIC_FTP=1 to override.");
});
