# Car and rocket icons

Cars and rockets that players build have no icon in their inventory unless the server makes and serves one.
The UGC server, which serves the icons, is on by default, but nothing reaches clients until you give the master server a renderer (step 2) and turn on the icon checksums (step 3).

When it's set up:

1. A client asks its world server for the checksum of a build's icon.
2. If the icon isn't made yet, the master server renders it with an icon renderer and stores it.
3. The world sends the client the checksum, and the client downloads the icon over HTTP from the UGC server.

The UGC server is its own program, `UgcServer`, so nothing that goes wrong serving the internet can take the master server down.
The master starts it with the chat and auth servers and stops it when the server shuts down.
If it stops, for example because it crashed, the master starts it again at once.
If it stops responding for 10 seconds, the master stops it and starts another.
If a UGC server the master started hasn't connected to it within 30 seconds, it starts another, waiting twice as long each time it fails, up to 5 minutes.
While the UGC server isn't serving icons, the worlds don't send clients icon checksums. They hold them and send them once it serves icons again, so players aren't logged out for trying to download an icon from it.
It runs on the same machine as the master server.

Every build of the same modules shares one icon, so each combination is rendered only once, the first time a client asks for it.
Brick-built (BBB) model icons are not made.

## Requirements

* An **unpacked** client at `client_location` in `sharedconfig.ini`. The renderer reads the client's models from it.
* An icon renderer for the machine that runs the master server. Any program that takes the arguments in [The renderer](#the-renderer) works.
* A free TCP port on the machine that runs the master server that every player's client can reach, for the icon downloads. The UGC server uses `2008` unless you set another.
* The `UgcServer` (`UgcServer.exe` on Windows) program next to `MasterServer`. It is built with the other servers.

## Server setup

### 1. Update the database

There is nothing to do by hand. The master server runs the new migrations the next time it starts.
They add the `ugc_file_checksums` table and give cars and rockets built before this update the build id the client asks for their icon with.

### 2. Configure the servers

The only setting you have to set is `ugc_renderer_path`. The others are shown with their defaults, which are used when a setting is missing.

In `ugcconfig.ini`, for the UGC server:

```ini
# The port clients download icons from. Must match UGCSERVERPORT in every client's boot.cfg. 0 turns it off
ugc_http_port=2008

# The address to listen on. 0.0.0.0 listens on every network interface
ugc_http_ip=0.0.0.0
```

In `sharedconfig.ini`, read by both the master server, which stores icons there, and the UGC server, which serves them from there:

```ini
# Where icons are stored, relative to the server binaries unless absolute
ugc_output_dir=ugc
```

In `masterconfig.ini`, for the master server:

```ini
# The renderer executable, relative to the server binaries unless absolute. No default
ugc_renderer_path=/path/to/renderer

# How many CPU threads the renderer may use for one icon, 0 for all of them
ugc_renderer_threads=2
```

On Windows, give the full path to the renderer's `.exe`, for example `ugc_renderer_path=C:\renderer\renderer.exe`.

When `ugc_renderer_path` is empty, nothing is rendered. Icons that are already stored are still served.

### The renderer

For each combination, the master runs the renderer once, on a worker thread, with these arguments:

```sh
<ugc_renderer_path> render --modules 1:<LOT>+1:<LOT>+1:<LOT> --client <client_location> --output <file>.dds --config <ugc_output_dir>/renderer.toml --replace
```

* `--modules` lists the module LOTs of the build, sorted, each with a `1:` in front.
* `--output` is where to write the icon, a DDS file. Replace any file already there.
* `--config` is a TOML file the master writes, with `backend = "cpu"` and `threads = <ugc_renderer_threads>`.

The renderer must exit with 0 once the icon is written. The master stops it, and anything it started, after 60 seconds.
If it fails, the last line it printed is put in the master's log.

### 3. Turn on the icon checksums in the world servers

They are off by default. In `worldconfig.ini`:

```ini
ugc_manifest=1
```

> [!WARNING]
> Only set `ugc_manifest=1` once the download port from step 2 is reachable by every client.
> A client that is sent a checksum but can't connect to download the icon logs the player out.
> A client that connects and gets an error (such as "404 Not Found") just goes without the icon.
> The worlds only send checksums while the UGC server is serving icons, but they can't tell whether clients can reach it.

### 4. Open the port

Allow incoming TCP connections on `ugc_http_port` (2008 here) in the firewall of the machine that runs the master server, and forward it on your router if players connect from outside your network.
On Windows, the firewall may ask whether to allow `UgcServer.exe` the first time it starts.

The UGC server only serves icons: it has none of the chat server's web API or WebSockets, and answers any other request with an empty "404 Not Found". It accepts at most 512 connections at once and 32 from one address, and closes connections that are idle for 30 seconds or send more than 16 KiB of requests.
One address may make 2048 requests at once, then 64 a second, and is answered with "429 Too Many Requests" past that.
Each world answers a client's first 1024 icon requests at once, then 32 a second, and ignores the rest.

### 5. Restart the server

Restart the master server, which restarts the other servers with it. The master's log should show:

```
UgcServer PID is <pid>
Making car and rocket icons with <ugc_renderer_path>
Received UGC server info, instance: 0 port: 0
The UGC server serves icons
```

If it says the renderer does not exist or that `client_location` is not set, fix that setting and restart.

The UGC server writes its own log in the `logs/UgcServer` folder, which should show:

```
Starting web server on http://0.0.0.0:2008
Serving UGC icons from <ugc_output_dir>
```

If `prestart_servers=0` is set in `masterconfig.ini`, the master starts none of the servers, so start `UgcServer` yourself after the master.
With `ugc_http_port=0`, the UGC server serves nothing, so the master never logs that it serves icons and the worlds send no checksums.

## Client setup

Every player adds these lines to their client's `boot.cfg`, next to the lines from [Allowing a user to connect to your server](../README.md#allowing-a-user-to-connect-to-your-server):

```cfg
UGCUSE3DSERVICES=7:0,
UGCSERVERIP=0:12.34.56.78,
UGCSERVERPORT=1:2008,
UGCSERVERDIR=0:3dservices,
```

* `UGCUSE3DSERVICES` must be `0`, as it already is for playing on the server.
* `UGCSERVERIP` is the public address of the machine running the master server and UGC server, like `AUTHSERVERIP`. Use `localhost` if the server runs on the same computer as the client.
* `UGCSERVERPORT` is the `ugc_http_port` from step 2.
* `UGCSERVERDIR` can be any folder name. The server ignores it.

Without `UGCSERVERIP` and `UGCSERVERPORT`, the client tries to download icons from its patch server instead, and logs the player out if it can't connect there (see the warning above).

## Checking that it works

1. Log in with a character that has a car or rocket, or build one.
2. The first time, the icon may take a moment to appear while it renders.
3. The icon is stored at `<ugc_output_dir>/modular/<combination id % 1000>/<combination id>/icon.dds.sd0`, the `% 1000` folder with 3 digits (such as `007`), and a row is added to `ugc_file_checksums`.

To see each step in the logs, set `log_debug_statements=1` in `sharedconfig.ini`. The world logs each icon request and answer, the master logs each icon it makes, and the UGC server logs each download.

You can also download an icon yourself. Take the `ugc_id` of a build whose icon has been made from the `ugc_modular_build` table, and pad it with zeros to 20 digits. The folder is the last three digits of the id:

```sh
curl -o icon.dds.sd0 http://12.34.56.78:2008/3dservices/BrickModels/UserMade/<last 3 digits>/<20 digit id>.dds.sd0
```

An answer of 404 means the build has no icon yet, or the stored file is missing.

## Troubleshooting

| What happens | Why, and what to do |
|---|---|
| Players are logged out when their client tries to download an icon | The client can't connect to `UGCSERVERIP`:`UGCSERVERPORT`. Check the client's `boot.cfg`, that the UGC server's log shows the web server starting, and the firewall and port forwarding. Set `ugc_manifest=0` until it works. |
| No icons, nothing in the logs | Check that `ugc_manifest=1` is in `worldconfig.ini`, not `masterconfig.ini`, and that the client has `UGCUSE3DSERVICES=7:0`. |
| `Failed to make the icon of combination ...` in the master's log | The renderer failed. The message ends with its last line of output. Check that `client_location` is an unpacked client. A failed combination is tried again after an hour, or when the master restarts. |
| `Too many icons are waiting to be made` | More than 256 different combinations were requested at once. The rest are made when clients ask again, such as the next time they log in. |
| `The UGC server does not serve icons` in the master's log | The UGC server stopped, stopped responding or lost its connection. Clients get no icons until it serves them again: the master starts it again and logs `The UGC server serves icons` once it does. If it doesn't, see the rows below and the UGC server's log. |
| `Failed to launch UgcServer` in the master's log | `UgcServer` is missing from the folder `MasterServer` is in. Rebuild, or copy it there with the other servers. The master keeps trying, up to every 5 minutes. |
| `Failed to start the UGC web server` in the UGC server's log | Another program uses `ugc_http_port`, or `ugc_http_ip` is not an address of this machine. It tries 10 times, a second apart, then stops. The master starts it again later (see `The UGC server did not connect` in its log). |
| Icons render but never appear | With `log_debug_statements=1`, look for `UGC download` lines in the UGC server's log. A 404 there means the file under `ugc_output_dir` was moved or deleted while a client was downloading it. A deleted car or rocket icon is rendered again the next time a client asks for it, so deleting `<ugc_output_dir>/modular` is a way to render every icon again. |
