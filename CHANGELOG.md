# Notas de versão

## v0.1.0-beta.2 · monitoramento térmico

Monitore a temperatura do ESP32-S3, da caixa e do ambiente no Home Assistant. O [painel térmico](home-assistant/termica/README.md) compara as três leituras, mostra as diferenças chip − caixa e caixa − ambiente e registra mínimas, máximas e horários dos picos nas últimas 24 horas.

- O Heltec publica duas novas entidades via MQTT Discovery e exibe as leituras no painel local. Os canais de telemetria LoRa permanecem iguais.
- O painel web permite definir um aviso visual por navegador. O pacote do Home Assistant cria uma notificação persistente após cinco minutos consecutivos no limite ou acima dele. O valor zero desativa esse aviso.
- Quem já usa a beta.1 precisa atualizar apenas o Heltec para obter as novas leituras. Faça backup das identidades antes da [atualização OTA](docs/OPERACAO.md#atualizar-o-heltec-sem-desmontar). O T1000-E e o coletor permanecem compatíveis.
- Para instalar o painel, substitua os quatro identificadores de exemplo pelos da sua instalação. Se já usa uma automação térmica, evite duplicar os avisos.

O mantenedor confirmou as leituras após atualizar o Heltec por OTA. O painel foi conferido com dados reais em uma instalação. O exemplo YAML para outras instalações usa identificadores fictícios. A distribuição inclui fontes e configurações de exemplo, sem firmware personalizado.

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
