# MeshTalk para MeshCore · Heltec Tracker V1 + T1000-E

[![GitHub Actions](https://github.com/MaxBoxBR/meshtalk-meshcore/actions/workflows/check.yml/badge.svg?branch=main)](https://github.com/MaxBoxBR/meshtalk-meshcore/actions/workflows/check.yml) [![MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**Grave o trajeto mesmo sem cobertura LoRa e recupere as posições quando o rádio voltar ao alcance. Envie um SOS via LoRa e veja o alerta no mapa quando houver posição GPS.** O T1000-E funciona como Companion BLE. O Heltec continua como repetidor e entrega ao servidor local os registros de um rastreador autorizado. O exemplo usa MQTT, SQLite e, opcionalmente, Home Assistant. Não exige um segundo Companion no servidor.

Extensão comunitária experimental, não oficial. Base: [MeshCore](https://github.com/meshcore-dev/MeshCore), revisão fixada em [UPSTREAM](UPSTREAM). Não instale um firmware genérico esperando que ele implemente o protocolo de trajetos.

**[Instalação passo a passo](docs/INSTALACAO.md)** · [MQTT, mapa e Home Assistant](docs/SERVIDOR.md) · [Atualização OTA e diagnóstico](docs/OPERACAO.md) · [English overview](README.en.md)

## Como funciona

```text
T1000-E ── LoRa/MeshCore ──► Heltec Tracker V1 ── Wi-Fi ──► broker MQTT
   ▲                               ▲                            │
   │                               │                            ▼
   └── confirmação por rádio ──────┴──── confirmação MQTT ── coletor SQLite
                                                               │
                                                mapa local e Home Assistant
```

O GPS gera um ponto por minuto quando a posição é válida e recente. O T1000-E agrupa até seis pontos e mantém os lotes em memória flash até receber a confirmação de gravação do coletor. O Heltec verifica o remetente e não exporta as conversas ou os trajetos dos demais contatos. A telemetria dos próprios sensores do repetidor é independente do rastreamento.

| Componente | O que está incluído |
|---|---|
| Heltec Wireless Tracker V1, ESP32-S3, 8 MB | Repetidor, dois DHT22/AM2302 opcionais, painel HTTP local, MQTT e OTA pelo navegador |
| SenseCAP Card Tracker T1000-E | Companion BLE, fila persistente, histórico e SOS por cinco cliques ou pelo app |
| Servidor Linux com Docker Compose | Coletor para um rastreador, histórico SQLite, exportação GeoJSON e integração MQTT Discovery |
| Navegador | Trajeto simples sem mapa de fundo; mapa vetorial de São Paulo opcional, servido localmente |

**Limites:** um rastreador autorizado por repetidor nesta versão. Até 192 lotes de seis pontos e oito espaços de SOS, sujeitos ao espaço livre e ao tamanho de cada lote. Até 19 h 12 min é o teto teórico de posições a uma por minuto, não uma garantia de autonomia. A fila cheia não sobrescreve registros pendentes. Não use o SOS como único recurso de emergência: o aviso pode atrasar ou não chegar. Confirmar gravação não significa que alguém viu o alerta.

## Validação da beta

O mantenedor confirmou o funcionamento em campo do Heltec Wireless Tracker V1 e do T1000-E e verificou a temperatura do chip no painel local e no Home Assistant após a atualização OTA. O pacote público foi preparado separadamente. O [GitHub Actions](https://github.com/MaxBoxBR/meshtalk-meshcore/actions/workflows/check.yml) testa o coletor e a configuração, compila os dois firmwares com dados fictícios e verifica a geração de BIN e UF2. A instalação em campo usa suas próprias identidades e configurações.

## Comece por aqui

1. Faça backup das identidades e configurações; use placas de teste com antenas adequadas.
2. Compile primeiro o Heltec e obtenha sua **chave pública**. Configure o T1000-E com essa chave e compile o UF2.
3. Autorize a **chave pública do T1000-E** no Heltec e no coletor. Adicione o Heltec aos contatos do T1000-E.
4. Ative o GPS e valide o percurso, o SOS de teste e a recuperação sem cobertura seguindo o [guia](docs/INSTALACAO.md).

Não há binário universal: o T1000-E precisa do destino correto e a instalação gera credenciais locais. Não compartilhe o conteúdo de `.local/`, `MeshCore/`, `collector/.env` ou `collector/data/`. O rádio deve obedecer às regras da sua região; confira o perfil e a potência antes de transmitir.

## Home Assistant

Conecte o Home Assistant ao mesmo broker MQTT do coletor e habilite a descoberta. Confira a posição e o horário do último GPS no dispositivo **MeshTalk T1000-E**. Para receber avisos no painel, copie [sos.yaml](home-assistant/sos.yaml) no editor YAML de uma automação e substitua o marcador pela chave pública do T1000-E em maiúsculas. O evento não é retido. Se o HA estiver desconectado, consulte o contador de SOS e o histórico. Veja o [guia do servidor](docs/SERVIDOR.md#3-home-assistant-opcional).

**[Painel térmico da beta.2](home-assistant/termica/README.md)** — Compare as temperaturas do ESP32-S3, da caixa e do ambiente, as duas diferenças térmicas e os horários das máximas nas últimas 24 horas. Veja [como configurar os alertas térmicos](docs/SERVIDOR.md#temperatura-do-repetidor).

## Para quem desenvolve

- `meshcore.patch` altera arquivos existentes. `overlay/` contém os arquivos novos, nos caminhos do MeshCore. `prepare.py` baixa a revisão exata, aplica as alterações e gera `MeshCore/platformio.local.ini` sem tocar em outros checkouts.
- `platformio.template.ini` contém as duas variantes. `collector/` é um projeto Docker separado, sem mapas, histórico nem senhas reais.
- [Testes, contribuições e publicação](CONTRIBUTING.md) · [Privacidade e segurança](SECURITY.md) · [Licença MIT da base MeshCore](LICENSE). Respeite as licenças de cada dependência, biblioteca e mapa baixado separadamente.
