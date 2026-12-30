# Guia de bancada · do código ao primeiro trajeto

Objetivo: instalar um par novo. Se já tem o sistema funcionando, **não substitua suas chaves nem faça um erase** para experimentar este pacote. Faça backup da identidade e das configurações por meios suportados pela versão que você usa. Se possível, use um par de teste. Não publique backups, QR de identidade, prints da serial, senhas ou coordenadas.

## 1. O que separar

- Heltec **Wireless Tracker V1**, ESP32-S3, flash de 8 MB, rádio SX1262, cabo USB de dados e antena da banda da placa. Não confunda com Wireless Stick, WiFi LoRa 32 ou outras revisões.
- Seeed SenseCAP **T1000-E**, nRF52840, LR1110, cabo magnético de dados e celular com app MeshCore. A variante é BLE, não Companion USB. Não use a gravação de outro modelo.
- Rede Wi-Fi de 2,4 GHz, broker MQTT local com autenticação e um computador ou servidor Linux com Docker Compose. O Home Assistant é opcional; o coletor é necessário para confirmar os registros.
- Opcional: dois DHT22/AM2302. Interno no GPIO5, externo no GPIO6. Para o sensor avulso, visto de frente, inscrições legíveis e pinos para baixo: 1 = 3V3, 2 = dados, 3 = sem ligação, 4 = GND. Use um resistor de pull-up de 4,7–10 kΩ por linha de dados a 3V3 se o módulo não o incluir. Confira o modelo e o esquema da sua placa antes de soldar. Faça as ligações sem alimentação. Sem sensores, as medidas podem aparecer nulas.
- Git, Python 3.10 ou superior e [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). Os exemplos usam PowerShell; em Linux use python3 e a porta correspondente. O primeiro build requer internet. Use um caminho curto, sem espaços, por exemplo C:\\radio\\meshtalk.

Extraia o ZIP de fontes ou clone seu fork. Abra o terminal onde estão `prepare.py` e `UPSTREAM`. Se já usa a extensão PlatformIO do VS Code, use o terminal do PlatformIO com `pio` no PATH. Alternativa no Windows:

```powershell
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install platformio
$env:Path = "$PWD\.venv\Scripts;" + $env:Path
python --version
git --version
pio --version
```

Confira a frequência autorizada na sua região e o perfil da sua rede **antes de ligar o rádio**. O exemplo abaixo reproduz o ensaio, não é uma recomendação regional. As duas placas precisam usar a mesma frequência, largura de banda, SF e CR. A variante herda BW 62,5 kHz e SF8 e define CR 4/8; as preferências já gravadas podem prevalecer. Confira também potência e limitações locais de ocupação do canal.

## 2. Compile e grave o Heltec

```powershell
python prepare.py --freq 923.125
pio device list
pio run -d MeshCore -e MeshTalk_Tracker_V1_sensor_repeater
```

O script baixa a base indicada em UPSTREAM, aplica o patch e copia as adições. Se o download for interrompido, renomeie a pasta gerada MeshCore antes de repetir. A primeira configuração gera só o ambiente do repetidor. Não publique a pasta gerada: ela contém dados de compilação específicos da instalação.

Conecte **apenas o Heltec** e troque COM5 pela sua porta. Feche qualquer outro monitor serial:

```powershell
pio run -d MeshCore -e MeshTalk_Tracker_V1_sensor_repeater -t upload --upload-port COM5
pio device monitor -p COM5 -b 115200 --eol CR
```

Se travar em Connecting, mantenha BOOT pressionado, toque RESET e solte BOOT quando começar a gravação. Use alimentação estável. O upload do PlatformIO inclui a tabela para 8 MB; não o trate como simples atualização de aplicativo se a tabela atual for diferente. Não faça erase. Se necessário, confira a porta novamente após o reset.

**Identidade A — Heltec**: anote os 64 dígitos hexadecimais da linha de inicialização do repetidor ou use o comando abaixo. Ignore o prefixo da resposta.

```text
get public.key
get radio
```

Na primeira instalação, guarde a senha inicial de `.local/admin.txt`. Altere-a por USB com `password NOVA_SENHA` antes de disponibilizar o rádio. A resposta mostra a senha por extenso. Uma senha salva anteriormente pode prevalecer. Não use a senha de administrador como senha MQTT ou PIN BLE. Para conferir a configuração OTA use `ota status`.

## 3. Personalize o T1000-E

Na raiz do pacote, coloque em `$gateway` somente a **chave pública A**, sem espaços ou prefixos. Use a mesma frequência da etapa anterior:

```powershell
$gateway = Read-Host "Chave publica do Heltec (64 hex)"
python prepare.py --freq 923.125 --gateway $gateway
pio run -d MeshCore -e MeshTalk_T1000E_tracker_ble
pio run -d MeshCore -e MeshTalk_T1000E_tracker_ble -t create_uf2
Get-Item .\MeshCore\.pio\build\MeshTalk_T1000E_tracker_ble\firmware.uf2
```

O UF2 já contém o destino. Se trocar a identidade do Heltec, recompile o T1000-E com a nova chave pública. Não distribua esse UF2 a terceiros: além do PIN inicial, ele seleciona o destino de dados pessoais.

1. Conecte o USB ao computador. Segure o botão do T1000-E e faça duas conexões rápidas do cabo magnético no dispositivo. Quando o LED verde ficar fixo, aguarde a unidade de gravação aparecer.
2. Copie **somente firmware.uf2** para a unidade do T1000-E. Espere que desapareça e o dispositivo reinicie. Não use Flash Erase na atualização normal. Veja o [procedimento da Seeed](https://wiki.seeedstudio.com/sensecap_t1000_e_meshcore/).
3. Conecte o app MeshCore via Bluetooth. O PIN inicial está em `.local/ble.txt`; um PIN salvo pode ter precedência. Confira o perfil de rádio e a chave pública no app.
4. **Identidade B — T1000-E**: copie a chave pública completa do Companion, 64 hexadecimais, sem espaços. Não use o identificador abreviado, endereço BLE, palavra de recuperação ou chave privada.

| Onde | O que informar |
|---|---|
| prepare.py --gateway | A: pública do Heltec |
| Contatos do T1000-E | Heltec com a mesma chave A |
| Heltec: local track | B: pública do T1000-E |
| Coletor: TRACK_PUBLIC_KEY | B: mesma chave do T1000-E |

## 4. Configure o Heltec pela serial

Abra novamente a serial a 115200, final de linha CR. Substitua os campos em maiúsculas sem colocar aspas. Use uma IPv4 privada do broker, não localhost, URL ou nome DNS. O caractere `|` separa os campos. Use usuários diferentes no coletor e no rádio.

```text
local wifi NOME_DA_REDE|SENHA_WIFI
local mqtt IP_DO_BROKER|1883|USUARIO_HELTEC|SENHA_MQTT
local track CHAVE_PUBLICA_B
local on
reboot
```

Após reconectar, envie cada comando separadamente:

```text
local status
local track status
get radio
advert.zerohop
```

Espere Wi-Fi e MQTT ativos e a chave B completa. O painel fica em `http://IP_DO_HELTEC/` e o JSON em `/api/status`, na mesma sub-rede. A configuração `local ...` é exclusiva da serial. A autorização de trajetos não concede privilégios de administração. Com o T1000-E próximo, salve o anúncio recebido como contato e confira a chave A. Se o contato for removido, a fila fica retida.

## 5. Suba o coletor e valide

Siga [Servidor](SERVIDOR.md) antes do teste. No T1000-E ative o GPS no app ou use quatro toques rápidos **para alternar**. Confira a posição ao ar livre. Não confunda o GPS do cartão com o GPS do telefone. Desative a divulgação de coordenadas em anúncios públicos se desejar privacidade.

| Ensaio | Procedimento | Resultado esperado |
|---|---|---|
| Normal | Com GPS válido, caminhe por pelo menos 6 minutos e atualize a página. | Um lote aparece nos logs e os pontos têm os horários do GPS. |
| Sem sinal | Anote a hora, desligue somente o Heltec por 15 minutos, caminhe e religue. | Pontos do intervalo desligado aparecem com os horários originais; a espera pode ser de 15 min ou mais. |
| Confirmação | Pare o coletor por alguns minutos, depois reinicie. | Após novas tentativas o histórico volta; o número de IDs únicos não aumenta por retransmissões. |
| SOS combinado | Avise os envolvidos antes. Dê cinco toques rápidos ou envie exatamente `SOS` ao contato do Heltec pelo app conectado ao T1000-E. | Novo evento no coletor e contador incrementado. Sem posição válida pode não haver marcador. O som inicial só indica gravação na fila. |
| Reinício | Reinicie o Heltec com alimentação definitiva e sem USB de dados. | MQTT e painel voltam; `ota status` responde no console administrativo por LoRa. |

Cada lote é enviado novamente até obter confirmação. O ACK por rádio normalmente depende de uma nova tentativa após o ACK MQTT. Um lote no log não comprova sozinho a recuperação offline: confira os horários no mapa ou no GeoJSON. Faça um ensaio de autonomia com GPS ligado antes de usar em campo.
