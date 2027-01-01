# MeshTalk • Desempenho térmico

Exemplo para **outra instalação** do Home Assistant com sensores em °C. Não importe em duplicidade se já configurou os auxiliares e a automação pela interface. Não é necessário instalar cartões externos.

## Uso

Na aba Térmica, compare as três temperaturas e as duas diferenças. A tabela informa a menor e a maior leitura de cada sensor e o horário local da máxima nas últimas 24 horas. O gráfico da diferença caixa − ambiente começa quando o sensor é criado. Leituras indisponíveis não entram como zero. A janela pode estar incompleta no primeiro dia ou após interrupções de telemetria. As máximas podem ter ocorrido em horários distintos. Compare as diferenças simultâneas no segundo gráfico.

No campo **Limite do chip**, use 0 para desativar ou escolha um valor positivo em °C. A automação cria uma notificação persistente no Home Assistant após cinco minutos consecutivos no limite ou acima dele. Ao perder a leitura ou baixar do limite, a espera é cancelada. Reiniciar o HA ou recarregar a automação reinicia a contagem. Não há desligamento nem envio ao celular. Para testar, ajuste temporariamente o limite abaixo da leitura do chip e restaure o valor após o teste.

## Instalar em outro Home Assistant

1. Faça backup. Nos dois YAML, substitua os quatro identificadores de exemplo pelos IDs do seu dispositivo MQTT.

| ID de exemplo | Entidade |
|---|---|
| sensor.exemplo_ambiente | Temperatura externa |
| sensor.exemplo_caixa | Temperatura interna |
| sensor.exemplo_esp32 | Temperatura ESP32-S3 |
| sensor.exemplo_chip_caixa | Diferença chip − caixa |

2. Carregue sensores.yaml como [pacote do Home Assistant](https://www.home-assistant.io/docs/configuration/packages/). Por exemplo, salve em config/packages/mt_termica.yaml e acrescente a linha abaixo ao bloco homeassistant existente em configuration.yaml se ainda não usar pacotes. Não duplique um bloco ou diretiva existente.

```yaml
homeassistant:
  packages: !include_dir_named packages
```

3. Verifique a configuração e reinicie o Home Assistant. Confira os IDs gerados, inclusive os nove sensores estatísticos. Ajuste os nomes do painel se houver conflitos. Mantenha o histórico dos sensores de origem habilitado. A [integração Statistics](https://www.home-assistant.io/integrations/statistics/) usa os registros disponíveis para reconstruir a janela.
4. Em um dashboard vazio, abra o editor de configuração bruta e cole painel.yaml. Num dashboard existente, acrescente somente o item da aba Térmica à lista views preservando as outras abas e a indentação. Confira os dois gráficos e deixe o limite em zero até decidir o valor. Não crie uma segunda automação para o mesmo aviso.

## Comparar a exposição ao sol

Registre pelo menos um ciclo completo de dia e noite antes de modificar a proteção. Depois, compare dias com condições semelhantes. Observe o horário do pico e a diferença entre a caixa e o ambiente no mesmo instante. Vento, nebulosidade e posição dos sensores podem alterar a comparação.
