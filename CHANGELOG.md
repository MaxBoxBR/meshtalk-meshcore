# Notas de versão

## v0.1.0-beta.1 · candidato comunitário

Primeira distribuição em código-fonte. Base MeshCore 1.17.1, revisão em UPSTREAM.

- Heltec Wireless Tracker V1: repetidor com sensores opcionais, Wi-Fi, MQTT, painel, OTA autorizada e uma identidade de rastreamento.
- T1000-E: Companion BLE com coleta GPS, fila em flash, SOS e entrega com confirmação após armazenamento.
- Coletor Docker, MQTT Discovery, SQLite, GeoJSON e visualização local de trajetos. A visualização simples é o padrão quando o arquivo de São Paulo não está instalado.
- As variantes foram separadas do ambiente de campo. A chave pública do destino é informada na compilação; a senha administrativa e o PIN de pareamento iniciais são gerados localmente. Não há identidades de campo predefinidas.
- Limitações: um rastreador, descarregamento por lotes com atraso, armazenamento finito e painel do Heltec somente na LAN. Mapas e bibliotecas do navegador não acompanham o ZIP.

Evidência de campo: instalação anterior validou recepção de SOS físico, sincronização após perda de cobertura, mapa e OTA. O pacote público requer nova validação em bancada com identidades próprias. Não se trata de lançamento oficial do MeshCore.
