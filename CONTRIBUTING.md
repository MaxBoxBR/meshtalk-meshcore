# Contribuições e publicação

A base está identificada pelo SHA completo em UPSTREAM, disponível em [meshcore-dev/MeshCore](https://github.com/meshcore-dev/MeshCore). O arquivo LICENSE conserva o aviso MIT do MeshCore. Este pacote distribui modificações e o coletor sob MIT; as dependências externas continuam sob as licenças de seus autores. Não incorpora o mapa nem os binários de terceiros.

## Testar

Na raiz desta distribuição, em um diretório sem espaços:

```bash
python -m unittest discover -s collector -v
python -m unittest test_prepare -v
python package.py
```

Esses testes não precisam de rádio nem de broker. Para o teste de build, em outra cópia limpa, use os comandos de [instalação](docs/INSTALACAO.md) e chave sintética de 64 hexadecimais, nunca uma chave de produção. Não coloque um build de teste em campo. O workflow testa a aplicação da extensão e compila os dois ambientes. Não faz upload de binários.

## Modificar a extensão

1. Trabalhe com uma árvore preparada e uma branch de contribuição. Reaplicar prepare.py conserva os ajustes de fontes existentes; ele regenera as configurações locais. Para uma base diferente, prepare uma nova pasta. Não reutilize uma árvore gerada por outra versão.
2. Arquivo novo: edite a cópia pública em overlay/ e teste em uma nova preparação. Para código original do MeshCore, edite os arquivos correspondentes na árvore gerada e regenere meshcore.patch na raiz do pacote. Não inclua cabeçalhos locais ou o platformio.local.ini. Exemplo em terminal com Git:

   ```bash
   git -C MeshCore diff --output=../meshcore.patch -- examples/companion_radio examples/simple_repeater variants/heltec_tracker/target.cpp
   ```

3. Revise as mudanças, repita os testes e informe revisão das placas, perfil de rádio, versões das ferramentas, resultados e limitações. Alterações de protocolo exigem teste cruzado e plano de migração. Registros sintéticos são preferíveis aos de campo. Nunca publique um teste real de SOS sem autorização.

## Publicar pelo GitHub, sem levar o projeto de trabalho

1. Rode `python package.py`. O ZIP de fontes em output/ usa uma lista explícita de arquivos permitidos, e vem acompanhado de um SHA-256. Extraia em **outra pasta vazia**, fora do repositório de trabalho. Inclua os arquivos ocultos. Não use a raiz do projeto privado nem a pasta MeshCore gerada.
2. Crie um repositório GitHub vazio, por exemplo meshtalk-meshcore, sem README ou licença automáticos. Comece privado se ainda estiver revisando a exposição das informações. Na pasta extraída, substitua SEU_USUARIO e confira todos os arquivos antes do commit:

   ```bash
   git init -b main
   git add .
   git diff --cached --stat
   git diff --cached --name-only
   git commit -m "MeshTalk: Heltec Tracker V1 and T1000-E offline tracking beta"
   git remote add origin https://github.com/SEU_USUARIO/meshtalk-meshcore.git
   git push -u origin main
   ```

3. Confira a aba Actions, faça o teste de bancada das duas placas e documente o resultado. Em Releases crie a tag **v0.1.0-beta.2**, marque como pré-lançamento e copie as notas do CHANGELOG. Anexe somente o ZIP de fontes e seu .sha256. Não envie .local, imagens personalizadas, .env, mapas, capturas ou bancos de dados. A publicação e a visibilidade são decisões do mantenedor.

Sugestão de descrição: “MeshCore offline GPS journal and SOS for Seeed T1000-E, Heltec Wireless Tracker V1 repeater, MQTT, Home Assistant and local OTA.” Tópicos sugeridos: meshcore, lora, esp32s3, nrf52840, mqtt, home-assistant, gps-tracking.
