# Deployment examples

These files are examples for the current backend, not a turnkey production installer. See the [project README](../README.md) for build requirements and [current implementation status](../docs/current-state.md).

## Local reverse proxy

The maintained configuration is [nginx/nginx.conf](nginx/nginx.conf). It serves `temp-portal/` on port 8088, forwards `/auth/` to HTTP port 8081, and forwards `/ws/` to WebSocket port 8080. Paths resolve against the repository root supplied as the Nginx prefix. This example uses plain HTTP and keeps generated proxy files under the ignored `logs/` directory.

With Nginx installed, run from the repository root:

```powershell
New-Item -ItemType Directory -Path logs -Force
$proxyPrefix = (Get-Location).Path.Replace('\', '/') + '/'
nginx -p $proxyPrefix -c deploy/nginx/nginx.conf -t
nginx -p $proxyPrefix -c deploy/nginx/nginx.conf
```

If using the existing local distribution, replace `nginx` with `.\nginx-1.31.3\nginx.exe`. Its bundled configuration is preserved; use the maintained example for new setup. Start the backend separately from the repository root. Avoid launching a second proxy while one already owns port 8088.

## Linux service templates

The [backend service](systemd/anime-database.service), [update service](systemd/anime-database-update.service), and [timer](systemd/anime-database-update.timer) contain host-specific usernames and `/home/lukeraykovitz/prod/Anime-Database-Project` paths. Adjust them before installing under `/etc/systemd/system/`.

The backend service runs `build-release/anime_database_project --server` from the repository root so `src/io` resolves correctly. The program does not support a `--port` option; listener constants currently live in `src/net/transport/net_service.hpp`.

Before enabling the update timer, review [scripts/deploy-main.sh](../scripts/deploy-main.sh):

- It resets the deployment checkout to `origin/main`, discarding tracked local changes. Keep development work elsewhere and review how runtime data is stored before using it.
- It builds Release with Ninja. Its CMake invocation does not supply a vcpkg toolchain; required Argon2 and CURL packages must already be discoverable or the invocation must be adapted.
- Existing assertion-based tests need a Debug build for meaningful validation; passing Release tests alone is insufficient.

These templates have not been deployed or exercised as part of the repository cleanup.

## Service administration

After adapting and installing the units, reload systemd and manage them explicitly:

```bash
sudo systemctl daemon-reload
sudo systemctl start anime-database.service
systemctl status anime-database.service
journalctl -u anime-database.service -f
```

The update timer checks every five minutes. Enable it only after a manual build, test, and restart succeeds. Stop the backend with `sudo systemctl stop anime-database.service`; disable automatic updates with `sudo systemctl disable --now anime-database-update.timer`.
