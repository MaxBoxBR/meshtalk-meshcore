# Operação, atualização e diagnóstico

## Rotina de campo

Antes de fixar o repetidor em local de difícil acesso, teste com alimentação definitiva, antena conectada e sem cabo de dados. Desligue e religue. Confira IP, reconexão ao broker, dados dos sensores, um lote GPS e o comando `ota status` via rádio. Guarde uma forma de recuperação física.

- Heltec: serial USB 115200, final CR. `local status` informa IP e conectividade. `local track status` exibe a chave salva; reinicie depois de alterá-la. `local track off`, `local mqtt-off` e `local off` desabilitam respectivamente a autorização, o broker e o monitor na próxima inicialização. Isso não apaga os trajetos do servidor.
- T1000-E: quatro cliques alternam o GPS, cinco rápidos enfileiram SOS. Não use cinco cliques para testar o GPS. Uma posição válida requer data, hora e fix recentes. Os registros comuns são amostrados a cada minuto, com tentativa inicial por volta de cinco minutos, lotes de até seis registros e novas tentativas espaçadas até 15 minutos. Um SOS é prioritário, com novas tentativas a cada minuto. SOS pendente pode atrasar o histórico.
- Acesso remoto: abra o app MeshCore no celular conectado ao T1000-E por BLE. Selecione o contato do repetidor, faça login administrativo e abra o console. Não envie comandos administrativos para canais públicos. Os comandos `local ...` exigem USB; o console remoto aceita os comandos administrativos do MeshCore e a autorização OTA.

## Consultar e alterar o servidor MQTT pelo painel

Este recurso exige a versão com **Servidor MQTT** no painel do Heltec. Não precisa regravar o T1000-E. O IP do broker só coincide com o do Home Assistant quando os dois estão no mesmo host. Use a porta do broker MQTT TCP, geralmente 1883, não a porta da interface do Home Assistant. O painel usa HTTP local: use apenas uma LAN confiável e não abra a porta para a internet.

1. No console administrativo do repetidor pelo rádio (ou por USB), consulte `mqtt status`. Anote o IP do Heltec e o destino MQTT anterior. A senha administrativa padrão deve ser trocada antes do acesso remoto.
2. Abra `http://IP_DO_HELTEC/` na mesma sub-rede. Em **Servidor MQTT**, informe o novo IPv4 privado e a porta. O painel mostra o comando `mqtt allow IP PORTA` para copiar para o console do Heltec. Somente autorize um servidor que você controla: ele receberá as credenciais MQTT existentes e a telemetria.
3. Cole apenas o código de 16 caracteres da resposta no painel. Ele vale cinco minutos, somente para o endereço autorizado e um envio. Para revogar antes de salvar, envie `mqtt cancel`. A autorização MQTT é independente da OTA; finalize ou cancele uma autorização de firmware antes da troca.
4. Clique em **Salvar e reiniciar**. Espere a reconexão e confira `mqtt status`, os sensores e o coletor. Um destino salvo não significa que o broker aceitou o login. Se falhar, repita o procedimento com o endereço anterior. O monitor não depende do MQTT para abrir a página.

O painel altera somente IP e porta. A senha e o usuário não são devolvidos pela API. O servidor não é testado antes de reiniciar. Para mudar credenciais, use `local mqtt IP|PORTA|USUARIO|SENHA` pela serial e reinicie. Essa configuração substitui o destino salvo pela página. Se o broker mudou de máquina, ajuste também `MQTT_HOST` e `MQTT_PORT` no coletor e verifique o broker da integração MQTT do Home Assistant.

## Atualizar o Heltec sem desmontar

A instalação inicial requer USB. O código usa duas partições de aplicativo e desativa o atualizador Wi-Fi genérico da base para usar o painel local. Esta OTA não atualiza bootloader, tabela de partições, T1000-E nem o servidor.

1. Compile novamente a variante Heltec a partir do mesmo diretório, mantendo as credenciais locais e a tabela de partições. Na raiz, PowerShell:

   ```powershell
   pio run -d MeshCore -e MeshTalk_Tracker_V1_sensor_repeater
   $app = ".\MeshCore\.pio\build\MeshTalk_Tracker_V1_sensor_repeater\firmware.bin"
   Copy-Item -LiteralPath $app -Destination .\heltec-v1.update.bin
   "ota allow " + (Get-FileHash -LiteralPath .\heltec-v1.update.bin -Algorithm SHA256).Hash
   ```

2. No console administrativo do **Heltec** pelo rádio ou USB, envie `ota status` e anote a versão e a partição. Envie em seguida a linha **completa** gerada no PowerShell. O número de 64 dígitos é o SHA-256 do arquivo, não uma chave de dispositivo. O Heltec devolve um código de **16 caracteres**, válido por cinco minutos e uma tentativa. Use `ota cancel` para cancelar antes de concluir.
3. Na mesma sub-rede do repetidor, abra `http://IP_DO_HELTEC/`. Escolha o mesmo arquivo `heltec-v1.update.bin`, digite só os 16 caracteres e envie. Não interrompa a energia. A imagem vai **por Wi-Fi**, não por LoRa. Nunca use UF2, imagem de fábrica ou firmware de NodeMCU.
4. Confira a nova partição, MQTT, sensores e posição recebida. A autorização exige o arquivo exato e o marcador da variante. Não há garantia de recuperação automática se uma aplicação válida não inicializar. Não instale arquivos de origem desconhecida.

## Diagnóstico prático

| Sintoma | Primeiro teste |
|---|---|
| Serial não responde | Verifique cabo de dados, porta, 115200, CR e monitor exclusivo. O T1000-E desta variante é BLE, não Companion USB. |
| Heltec não aparece | Confira os perfis salvos, envie `advert.zerohop` por USB com os dois rádios próximos, confirme o contato e a chave A. |
| Painel 403 | Confira a sub-rede. O painel exige LAN privada na mesma sub-rede; receber MQTT não prova acesso HTTP. |
| OTA não começa | Consulte `/api/ota`. Se ready=false, autorize de novo. Use apenas o código de 16 caracteres na página. Confira capacity e extensão. |
| Só aparecem leituras ambientais | Confirme a chave B no Heltec e no .env, o contato A no T1000-E, GPS com hora atual e a assinatura MQTT em /ingest. |
| Há histórico mas sem confirmação | Verifique permissão de publicação do coletor em /ack e leitura no Heltec. Um novo envio pode ser necessário para receber a confirmação por rádio. |
| SOS sem ponto | SOS sem fix é aceito. O horário de recebimento no servidor não substitui um horário de aquisição ausente. |
| Mapa vazio | Use /offline; teste /route.json?hours=168. Sem posições válidas não há linha. Se /offline funciona, confira assets, estilos e HTTP 206 do PMTiles. |
| Trocou a placa ou apagou a identidade | Reconfira A no firmware e nos contatos. Se B mudou, reautorize no Heltec e no coletor. O histórico antigo continua vinculado à identidade anterior. |

## Reversão

Guarde os binários privados anteriores, configuração de rádio e backup da identidade fora do Git. Para o Heltec use USB e a imagem correta para a mesma tabela; para o T1000-E use o UF2 anterior compatível. Aguarde a fila esvaziar antes de mudar de variante: outros firmwares podem deixar de ler o diário. Não formate o sistema de arquivos para resolver problemas de pareamento. Restaurar o firmware não restaura uma identidade perdida.
