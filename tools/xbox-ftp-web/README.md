# Xbox 360 FTP Web

A small local web UI for browsing and transferring files to an Xbox 360 FTP server.

## Run

```bash
cd tools/xbox-ftp-web
npm install
npm start
```

Open http://127.0.0.1:3000

Enter the Xbox IP address shown by Aurora/XeXMenu, FTP port, username, and password.

The server only permits private/local IPv4 FTP targets by default. This is intentional because it is designed for an Xbox on your LAN.

## Chromebook note

A browser cannot connect directly to FTP. The Node process must run on the same local network as the Xbox. On ChromeOS this means using a local Linux/Node environment or another local device running this helper; a GitHub Pages or cloud-hosted copy cannot normally reach a 192.168.x.x Xbox.
