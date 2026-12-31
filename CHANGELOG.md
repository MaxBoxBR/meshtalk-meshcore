# Notas de versão

## v0.1.0-beta.1 · pré-release comunitária

Primeira distribuição em código-fonte. Base MeshCore 1.17.1, revisão em UPSTREAM.

- Heltec Wireless Tracker V1: repetidor com sensores opcionais, Wi-Fi, MQTT, painel, OTA autorizada e uma identidade de rastreamento.
- T1000-E: Companion BLE com coleta GPS, fila em flash, SOS e entrega com confirmação após armazenamento.
- Coletor Docker, MQTT Discovery, SQLite, GeoJSON e visualização local de trajetos. A visualização simples é o padrão quando o arquivo de São Paulo não está instalado.
- As variantes foram separadas do ambiente de campo. A chave pública do destino é informada na compilação; a senha administrativa e o PIN de pareamento iniciais são gerados localmente. Não há identidades de campo predefinidas.
- Limitações: um rastreador, descarregamento por lotes com atraso, armazenamento finito e painel do Heltec somente na LAN. Mapas e bibliotecas do navegador não acompanham o ZIP.

## Validação e instalação

O mantenedor confirmou o funcionamento em campo de uma instalação anterior nas duas placas. A distribuição pública foi preparada separadamente e ainda precisa de validação física com as configurações de cada instalação.

Use o pacote de fontes e confira o SHA-256 antes de compilar. A senha inicial e o PIN são gerados localmente. O Companion precisa da chave pública do seu repetidor. Faça backup das identidades antes de gravar as placas.

O SOS depende da cobertura e pode atrasar ou não chegar. Confira o horário da última posição válida. Use outro meio de comunicação para emergências.
