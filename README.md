# Monitoring System

A lightweight C++ / Qt5 (or Qt6) client-server system monitoring suite. Client agents collect host telemetry (CPU, RAM, disk, network status, idle time) and stream it over TLS-encrypted WebSockets (`wss://`) to a central server backed by MySQL. Both server and client ship with a clean, dark-themed Qt desktop UI.

## Architecture

- **`Server`** (`Boost.Asio` / `Boost.Beast` + `OpenSSL` + `MySQL Connector/C++`): Async TLS WebSocket server with constant-time authentication, strict JSON/metric validation, connection & message limits, and reusable prepared statements with automatic DB reconnection.
- **`Client`** (`Boost.Asio` / `Boost.Beast` + `OpenSSL`): Linux telemetry agent reading directly from `/proc` and `/sys` (no shell commands), with strict TLS certificate + hostname verification, per-operation timeouts, exponential-backoff reconnects, and graceful shutdown.
- **`ServerUI`** (`Qt Widgets` + `QtSql` + `QtCharts`): Tabbed server console featuring live fleet overview cards, time-series resource charts, searchable telemetry explorer with safe CSV export, and color-coded server logs.
- **`ClientUI`** (`Qt Widgets`): Live agent dashboard showing real-time CPU/RAM/disk cards, host metadata, connection status, and activity logs.

## Screenshots

### Server Console — Live Fleet Overview
Summary cards, online status, threshold color coding (`>= 70%` warning, `>= 90%` critical), and double-click drill-down into charts.

![ServerUI Overview](docs/screenshots/server-overview.png)

### Server Console — Resource Usage Charts
Real-time CPU, RAM, and Disk utilization plotted on a timestamp axis with series toggles and latest/peak summary stats.

![ServerUI Charts](docs/screenshots/server-charts.png)

### Server Console — Data Explorer
Parameterized search across `system_Info` and `client_details` with row limits and formula-safe CSV export.

![ServerUI Data Explorer](docs/screenshots/server-data-explorer.png)

### Server Console — Live Server Logs
Color-coded, bounded live output from the managed server process.

![ServerUI Logs](docs/screenshots/server-logs.png)

### Client Agent Dashboard
Real-time host CPU, memory, and disk utilization cards, network metadata, connection badge, and activity feed.

![ClientUI Dashboard](docs/screenshots/client-dashboard.png)

## Dependencies (Ubuntu 22.04 / 24.04)

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake libboost-dev libssl-dev \
    nlohmann-json3-dev libmysqlcppconn-dev mysql-server \
    qtbase5-dev libqt5charts5-dev libqt5sql5-mysql
```

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

All executables are placed in `build/bin/`:
- `build/bin/Server`
- `build/bin/Client`
- `build/bin/ServerUI`
- `build/bin/ClientUI`

To build headless (without Qt UIs):

```bash
cmake -S . -B build -DMONITOR_BUILD_UI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

## Setup & Configuration

1. **Generate TLS certificates** (do not commit private keys):
   ```bash
   chmod +x scripts/generate_certs.sh
   ./scripts/generate_certs.sh localhost 127.0.0.1
   ```

2. **Create a least-privilege MySQL user** (recommended over `root`):
   ```sql
   CREATE DATABASE IF NOT EXISTS Sysmonitor;
   CREATE USER 'monitor_user'@'localhost' IDENTIFIED BY 'replace-with-strong-password';
   GRANT SELECT, INSERT, UPDATE, CREATE, INDEX, REFERENCES ON Sysmonitor.* TO 'monitor_user'@'localhost';
   FLUSH PRIVILEGES;
   ```

3. **Create local config files** from the examples (both `config.json` files are git-ignored):
   ```bash
   cp Server/config.example.json Server/config.json
   cp Client/config.example.json Client/config.json
   chmod 600 Server/config.json Client/config.json
   ```

4. **Set a strong shared authentication key** (at least 16 characters, e.g. `openssl rand -hex 32`) either in `config.json` or via environment variables:
   - `MONITOR_AUTH_KEY` (server & client)
   - `MONITOR_DB_PASSWORD` (server & ServerUI)
   - `MONITOR_TLS_KEY_PASSWORD` (optional, if your private key is encrypted)

## Running

### Desktop UIs
```bash
./build/bin/ServerUI
./build/bin/ClientUI
```
Select `Server/config.json` or `Client/config.json` in the top configuration bar and click **Start server** / **Start client**.

### CLI / Headless
```bash
MONITOR_AUTH_KEY="your-secret" MONITOR_DB_PASSWORD="your-db-password" \
    ./build/bin/Server Server/config.json

MONITOR_AUTH_KEY="your-secret" \
    ./build/bin/Client Client/config.json
```