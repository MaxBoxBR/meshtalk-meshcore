# MeshTalk for MeshCore

[![GitHub Actions](https://github.com/MaxBoxBR/meshtalk-meshcore/actions/workflows/check.yml/badge.svg?branch=main)](https://github.com/MaxBoxBR/meshtalk-meshcore/actions/workflows/check.yml) [![MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

The maintainer reports successful field use of an earlier installation on both boards. The public beta is built separately with test settings in GitHub Actions.

[Thermal dashboard for Home Assistant](home-assistant/termica/README.md) · Beta 2 adds chip and enclosure monitoring, 24-hour extremes and an adjustable alert. Existing beta 1 installations only need a repeater firmware update for the new readings.

An unofficial, experimental MeshCore extension for one Seeed SenseCAP T1000-E BLE companion and one Heltec Wireless Tracker V1 (ESP32-S3, 8 MB) repeater. The tracker queues GPS points offline. The gateway forwards authorized batches to a private MQTT broker. The Python service commits them to SQLite before acknowledging storage. Home Assistant discovery, two optional DHT22 sensors, offline route view and LAN OTA are included.

[Português · guia completo](README.md) · [Hardware and installation](docs/INSTALACAO.md) · [Collector](docs/SERVIDOR.md)

1. Install Python 3.10+, Git and PlatformIO Core. Use a short path without spaces. Back up identities, contacts and settings. Connect appropriate antennas. Only use frequencies, power and airtime permitted in your region. The template uses 62.5 kHz, SF8, CR 4/8; check saved settings on both devices.
2. From the repository root run `python prepare.py --freq YOUR_MHZ`. Run `pio run -d MeshCore -e MeshTalk_Tracker_V1_sensor_repeater -t upload --upload-port YOUR_PORT`. Check the initial password in `.local/admin.txt` on fresh installs only. Change it over USB. Get the repeater's public key with `get public.key` at 115200 baud (CR). Never publish personalized binaries or credentials.
3. Repeat the preparation command with `--gateway HELTEC_PUBLIC_KEY` (64 hex digits). Run `pio run -d MeshCore -e MeshTalk_T1000E_tracker_ble -t create_uf2`. Copy the resulting firmware.uf2 to the T1000-E bootloader drive, without erasing. Pair via BLE, check the PIN in `.local/ble.txt` for new devices, add the repeater as a contact and enable GPS.
4. On Heltec USB enter `local wifi SSID|PASSWORD`, `local mqtt PRIVATE_IPV4|1883|USER|PASSWORD`, `local track T1000_PUBLIC_KEY`, `local on`, then `reboot`. Confirm `local status` and `local track status`. Only the public T1000-E key goes into the collector.
5. In `collector/` copy `.env.example` to `.env`, fill it in and run `docker compose up -d --build`. The broker is separate. HTTP defaults to loopback, port 8091. Use a trusted, isolated network. MQTT and HTTP are not TLS-protected. Do not expose this service to the internet.
6. Verify a fresh outdoor GPS fix and stored records before testing offline recovery. Five quick taps queue an SOS, even without a fix. **Not a guaranteed emergency system.** A storage confirmation does not mean a person received help.

The pinned revision is in [UPSTREAM](UPSTREAM); see [MeshCore](https://github.com/meshcore-dev/MeshCore) and [license](LICENSE). Use only with informed consent. Do not publish personal tracks or private keys.
