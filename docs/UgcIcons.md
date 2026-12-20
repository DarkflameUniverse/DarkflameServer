# Car and rocket icons

Cars and rockets that players build have no icon in their inventory unless the server makes and serves one.
This is optional: a server without it works as before.

When it's set up:

1. A client asks its world server for the checksum of a build's icon.
2. If the icon isn't made yet, the master server renders it with [cop2](https://github.com/LU-Rebuilt/cop2) and stores it.
3. The world sends the client the checksum, and the client downloads the icon over HTTP from the master server.

Every build of the same modules shares one icon, so each combination is rendered only once, the first time a client asks for it.
Brick-built (BBB) model icons are not made.

## Requirements

* An **unpacked** client at `client_location` in `sharedconfig.ini`. cop2 reads the client's models from it.
* cop2, built for the machine that runs the master server. See the [cop2 repository](https://github.com/LU-Rebuilt/cop2) for how to build it.
* A free TCP port that every player's client can reach, for the icon downloads. The examples below use `2008`.

## Server setup

### 1. Update the database

There is nothing to do by hand. The master server runs the new migrations the next time it starts.
They add the `ugc_file_checksums` table and give cars and rockets built before this update the build id the client asks for their icon with.

### 2. Configure the master server

In `masterconfig.ini`:

```ini
# The port clients download icons from. Must match UGCSERVERPORT in every client's boot.cfg
ugc_http_port=2008

# The address to listen on. 0.0.0.0 listens on every network interface
ugc_http_ip=0.0.0.0

# Where icons are stored, relative to the server binaries unless absolute
ugc_output_dir=ugc

# The cop2 executable, relative to the server binaries unless absolute
ugc_renderer_path=/path/to/cop2

# How many CPU threads cop2 may use for one icon, 0 for all of them
ugc_renderer_threads=2
```

On Windows, give the full path to `cop2.exe`, for example `ugc_renderer_path=C:\cop2\cop2.exe`.

When `ugc_renderer_path` is empty, nothing is rendered. Icons that are already stored are still served.

### 3. Turn on the icon checksums in the world servers

In `worldconfig.ini`:

```ini
ugc_manifest=1
```

> [!WARNING]
> Only set `ugc_manifest=1` once the download port from step 2 is reachable by every client.
> A client that is sent a checksum but can't connect to download the icon logs the player out.
> A client that connects and gets an error (such as "404 Not Found") just goes without the icon.

### 4. Open the port

Allow incoming TCP connections on `ugc_http_port` (2008 here) in the firewall of the machine that runs the master server, and forward it on your router if players connect from outside your network.

The download server only serves icons. It accepts at most 512 connections at once and closes connections that are idle for 30 seconds.

### 5. Restart the server

Restart the master server, which restarts the other servers with it. Its log should show:

```
Starting web server on http://0.0.0.0:2008
Serving UGC icons from <ugc_output_dir>
Making car and rocket icons with <ugc_renderer_path>
```

If the last line says the renderer does not exist or that `client_location` is not set, fix that setting and restart.

## Client setup

Every player adds these lines to their client's `boot.cfg`, next to the lines from [Allowing a user to connect to your server](../README.md#allowing-a-user-to-connect-to-your-server):

```cfg
UGCUSE3DSERVICES=7:0,
UGCSERVERIP=0:12.34.56.78,
UGCSERVERPORT=1:2008,
UGCSERVERDIR=0:3dservices,
```

* `UGCUSE3DSERVICES` must be `0`, as it already is for playing on the server.
* `UGCSERVERIP` is the public address of the machine running the master server, like `AUTHSERVERIP`. Use `localhost` if the server runs on the same computer as the client.
* `UGCSERVERPORT` is the `ugc_http_port` from step 2.
* `UGCSERVERDIR` can be any folder name. The server ignores it.

Without `UGCSERVERIP` and `UGCSERVERPORT`, the client tries to download icons from its patch server instead, and logs the player out if it can't connect there (see the warning above).

## Checking that it works

1. Log in with a character that has a car or rocket, or build one.
2. The first time, the icon may take a moment to appear while it renders. Rendering one icon takes cop2 about a tenth of a second.
3. The icon is stored at `<ugc_output_dir>/modular/<combination id % 1000>/<combination id>/icon.dds.sd0`, and a row is added to `ugc_file_checksums`.

To see each step in the logs, set `log_debug_statements=1` in `sharedconfig.ini`. The world logs each icon request and answer, and the master logs each icon it makes.

You can also download an icon yourself. Take the `ugc_id` of a build whose icon has been made from the `ugc_modular_build` table, and pad it with zeros to 20 digits. The folder is the last three digits of the id:

```sh
curl -o icon.dds.sd0 http://12.34.56.78:2008/3dservices/BrickModels/UserMade/<last 3 digits>/<20 digit id>.dds.sd0
```

An answer of 404 means the build has no icon yet, or the stored file is missing.

## Troubleshooting

| What happens | Why, and what to do |
|---|---|
| Players are logged out when their client tries to download an icon | The client can't connect to `UGCSERVERIP`:`UGCSERVERPORT`. Check the client's `boot.cfg`, that the master's log shows the web server starting, and the firewall and port forwarding. Set `ugc_manifest=0` until it works. |
| No icons, nothing in the logs | Check that `ugc_manifest=1` is in `worldconfig.ini`, not `masterconfig.ini`, and that the client has `UGCUSE3DSERVICES=7:0`. |
| `Failed to make the icon of combination ...` in the master's log | cop2 failed. The message ends with cop2's last line of output. Check that `client_location` is an unpacked client. A failed combination is tried again after an hour, or when the master restarts. |
| `Too many icons are waiting to be made` | More than 256 different combinations were requested at once. The rest are made when clients ask again, such as the next time they log in. |
| Icons render but never appear | With `log_debug_statements=1`, look for `UGC download` lines in the master's log. A 404 there means the file under `ugc_output_dir` was moved or deleted. Delete its row from `ugc_file_checksums` and it is rendered again on the next request. |
