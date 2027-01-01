# Coletor local, MQTT e Home Assistant

A arquitetura usa **um broker MQTT que você já administra**. O Compose deste diretório inicia somente o coletor. Não instale outro broker na mesma porta por engano. Use uma rede privada isolada. Os exemplos não fornecem TLS. Não encaminhe portas no roteador.

## 1. Instalar no Linux

Se compilou no Windows, copie **só a pasta collector do pacote limpo**. Não copie a pasta do firmware, a pasta .local, dados de outro usuário ou configurações preenchidas. No PowerShell, na raiz:

```powershell
scp -r .\collector USUARIO@IP_DO_SERVIDOR:~/meshtalk-collector
```

No Linux, entre na pasta que contém compose.yaml. Em instalação nova:

```bash
cd ~/meshtalk-collector
umask 077
mkdir -p data
cp -n .env.example .env
nano .env
```

- `TRACK_PUBLIC_KEY`: chave pública **B do T1000-E**, 64 caracteres hexadecimais. O coletor converte para maiúsculas.
- `MQTT_HOST`: IPv4 privada do broker acessível pelo container. Use o IP da LAN, não 127.0.0.1, nem o endereço do rádio. `MQTT_PORT`: normalmente 1883.
- `MQTT_USER` e `MQTT_PASSWORD`: conta própria do coletor. Para senhas com $ ou # use aspas simples no arquivo .env. Não cole sua senha em chats ou tickets.
- `TRACK_HTTP_USER` e `TRACK_HTTP_PASSWORD`: credenciais exclusivas do histórico. Se um deles estiver vazio, a interface web não inicia; MQTT e SQLite continuam.
- `TRACK_BIND_IP`: por padrão 127.0.0.1. Para abrir a página de outro computador, informe a IPv4 da interface LAN **do servidor Docker**, não do Heltec. Se pretende acessar pela internet, use VPN ou proxy autenticado com TLS, nunca encaminhamento direto da porta.

```bash
chmod 600 .env
sudo docker compose config --quiet
sudo docker compose up -d --build
sudo docker compose ps
sudo docker compose logs --tail=30
```

Procure `MQTT connected` e depois `Stored ...`. A mensagem de início do processo, sozinha, não confirma autenticação. Se alterar o .env, rode `sudo docker compose up -d --force-recreate`. Não apague `data/`. O SQLite fica em `data/track.sqlite3`. Faça backup com o serviço parado ou usando backup consistente do SQLite; copiar só o banco com gravações ativas pode omitir o WAL.

Acesse `http://IP_DO_SERVIDOR:8091/`. Sem mapas, a página mostra o traçado sobre fundo simples. Para acessar o padrão de loopback de outra máquina use um túnel SSH no computador cliente:

```bash
ssh -L 8091:127.0.0.1:8091 USUARIO@IP_DO_SERVIDOR
```

Mantenha a sessão aberta e acesse `http://127.0.0.1:8091/`. A porta 8091 é do histórico. O painel do Heltec usa a porta 80 de **outro IP**.

## 2. MQTT privado

O prefixo é `meshtalk/track/CHAVE_B_EM_MAIUSCULAS`. O Heltec usa exatamente uma chave autorizada; não há assinatura global da rede MeshCore. Configure ACLs por usuário no broker para que só o coletor possa confirmar a gravação.

| Sufixo | Quem publica | Significado |
|---|---|---|
| /ingest | Heltec | Lote com dados GPS/SOS, sem retenção |
| /ack | Coletor | Identificador do lote após commit, sem retenção |
| /collector | Coletor | online/offline |
| /location e /last_fix | Coletor | Última posição válida e data, não necessariamente atuais |
| /count e /sos_count | Coletor | Contadores acumulados |
| /last_sos e /sos_event | Coletor | Último recebimento e evento novo não retido |

O Heltec também publica `meshtalk/meshtalk_ID/state` e `/availability` com o ID do dispositivo. Ambos os serviços usam MQTT Discovery em `homeassistant/...`. Para conferir nomes e permissões, veja [LocalMonitor.cpp](../overlay/variants/heltec_tracker/LocalMonitor.cpp) e [collector.py](../collector/collector.py). Não autorize outros clientes a publicar em /ack ou /ingest. As informações do broker são legíveis por quem possui acesso aos tópicos.

Para verificar a chegada sem imprimir coordenadas, se tiver mosquitto-clients e um arquivo de configuração local para as credenciais de leitura:

```bash
mosquitto_sub -h IP_DO_BROKER -t 'meshtalk/track/CHAVE_B_EM_MAIUSCULAS/+' -F '%t'
```

Não compartilhe a saída sem ocultar IDs. O ACK do coletor vem após a persistência, não após uma automação do Home Assistant.

## 3. Home Assistant (opcional)

Adicione a [integração MQTT](https://www.home-assistant.io/integrations/mqtt/) apontando para o mesmo broker e habilite a descoberta. Procure os dispositivos **MeshTalk T1000-E** e **MeshTalk Tracker Repeater**. Se o HA entrou depois, reinicie o coletor e verifique a leitura dos tópicos discovery. Um contador com valor zero é diferente de uma entidade indisponível.

[Arquivo YAML](../home-assistant/sos.yaml) para colar no editor YAML de **uma automação**. Troque CHAVE_B_EM_MAIUSCULAS pela chave B completa. Teste primeiro com um aviso combinado. Este exemplo cria notificação no painel, não push no celular:

```yaml
alias: MeshTalk - SOS do rastreador
triggers:
  - trigger: mqtt
    topic: meshtalk/track/CHAVE_B_EM_MAIUSCULAS/sos_event
actions:
  - action: persistent_notification.create
    data:
      title: "MeshTalk · SOS recebido"
      message: "Evento {{ trigger.payload_json.id }} recebido em {{ trigger.payload_json.received }}. Confira o horário do último GPS antes de usar a posição."
mode: queued
```

Se o HA estiver desconectado, o evento não retido pode ser perdido. Consulte também a contagem e o histórico. A última posição válida pode ser anterior ao SOS; nunca a apresente como posição do alerta sem verificar o horário.

### Temperatura do repetidor

Atualize apenas o Heltec. Em **Configurações → Dispositivos e serviços → MQTT → MeshTalk Tracker Repeater**, procure **Temperatura ESP32-S3** e **Diferença chip − caixa**. Adicione as entidades ao painel desejado. A telemetria LoRa mantém os canais 1 (chip), 2 (DHT22 interno) e 3 (DHT22 externo).

O painel local consulta o chip a cada 5 s, o DHT22 é lido a cada 30 s e o estado MQTT é enviado a cada minuto. A diferença em °C é a leitura do chip menos a última temperatura interna da caixa. Se a caixa estiver a 34,4 °C e o chip a 49 °C, a diferença será 14,6 °C. Sem a leitura interna válida, a diferença fica desconhecida. A leitura do chip serve para acompanhar tendências.

- **Painel web** — Informe um limite em °C e clique em **Salvar**. A página avisa ao atingir ou ultrapassar esse valor. O limite fica no navegador, por endereço, e começa desativado.
- **Home Assistant** — Copie [alerta-chip.yaml](../home-assistant/alerta-chip.yaml) para `config/blueprints/automation/meshtalk/alerta-chip.yaml`, recarregue as automações e crie uma automação a partir do modelo. Selecione o sensor de temperatura do chip e informe o limite na unidade exibida por essa entidade. Observe a instalação antes de escolher o valor. Uma notificação persistente aparece no painel do HA quando a temperatura permanece no limite ou acima dele durante o intervalo escolhido. A contagem reinicia se o HA reiniciar ou a automação for recarregada. Não envia push por padrão.
- Para testar, use temporariamente um limite abaixo da leitura atual e restaure o valor desejado após o aviso. Os dois alertas são independentes e não desligam o equipamento.

Veja o [painel térmico de 24 horas](../home-assistant/termica/README.md) para gráficos comparativos, extremos, horários e alerta com limite ajustável. Use apenas uma automação de aviso para cada chip.

## 4. Mapa detalhado opcional

O coletor funciona sem o pacote de São Paulo em `/offline`. Para a base vetorial, baixe apenas dados cuja redistribuição e uso sejam permitidos. Os arquivos **não** fazem parte desta distribuição. Confira o [catálogo e os recursos Carcará](https://github.com/Murkiriel/carcara) e a [documentação de estilos](https://github.com/Murkiriel/carcara/blob/main/docs/ESTILOS.md). Use a versão detalhada SP, esquema Protomaps v4, e os recursos da mesma geração. Confira tamanho e SHA-256 do catálogo antes de extrair, como usuário comum, em uma pasta nova.

```bash
cd ~/meshtalk-collector
bash maps-sp.sh
ls -lh data/maps/carcara-SP.pmtiles data/maps/styles/light.json
```

As três bibliotecas são baixadas só na instalação. Sirva apenas recursos confiáveis. Confira os créditos no mapa: © colaboradores do OpenStreetMap (ODbL), Protomaps, IBGE e demais créditos da geração usada, inclusive ESA WorldCover quando aplicável. O nome SP e a posição inicial estão em map.html. Para outro estado, ajuste a URL do arquivo, centro e rótulos antes de reconstruir. O histórico continua acessível em `/offline`, `/route.json?hours=24` e `/route.geojson?hours=168`. O limite de consulta é sete dias; isso **não** exclui registros antigos do banco.
