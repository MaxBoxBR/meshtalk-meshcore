#!/usr/bin/env bash
# Run as the owner of data/maps, not as root. Downloads only; does not start Docker.
set -euo pipefail
cd "$(dirname "$0")"
for util in python3 wget sha256sum tar; do command -v "$util" >/dev/null || { echo "Falta $util"; exit 1; }; done
mkdir -p data/maps
cd data/maps
if [[ -e carcara-SP.pmtiles || -e styles/light.json ]]; then
  echo 'Já há arquivos locais. Preserve-os e use uma pasta nova para atualizar.'
  exit 1
fi
wget -O catalogo.json https://raw.githubusercontent.com/murkiriel/carcara/main/catalogo.json
python3 - <<'PY'
import json
from pathlib import Path
import re
import shutil
import subprocess

catalog = json.loads(Path('catalogo.json').read_text(encoding='utf-8'))
base = catalog['release_url']
if not re.fullmatch(r'https://github\.com/murkiriel/carcara/releases/download/[\w.-]+/', base, re.I):
    raise SystemExit('URL da versão inesperada. Confira o catálogo.')
if catalog['tileset']['version'].split('.')[0] != '4':
    raise SystemExit('Esquema incompatível. Reavalie o estilo.')
files = [(catalog['resources'], 'carcara-recursos.tar.gz'), (catalog['states']['SP'], 'carcara-SP.pmtiles')]
if sum(item['bytes'] for item, _ in files) + 512*1024**2 > shutil.disk_usage('.').free:
    raise SystemExit('Sem espaço para o download e a reserva mínima de instalação.')
for entry, name in files:
    if entry['file'] != name or not re.fullmatch('[a-f0-9]{64}', entry['sha256']):
        raise SystemExit('Nome ou checksum inesperado.')
    partial = Path(name + '.part')
    subprocess.run(['wget', '-O', str(partial), base + name], check=True)
    if partial.stat().st_size != entry['bytes']:
        raise SystemExit('Tamanho incorreto: ' + name)
    subprocess.run(['sha256sum', '-c', '-'], input=entry['sha256']+'  '+str(partial)+'\n', text=True, check=True)
    partial.replace(name)
print(catalog['attribution'])
PY
tar -xzf carcara-recursos.tar.gz
test -s styles/light.json
wget -O maplibre-gl.js https://unpkg.com/maplibre-gl@4.7.1/dist/maplibre-gl.js
wget -O maplibre-gl.css https://unpkg.com/maplibre-gl@4.7.1/dist/maplibre-gl.css
wget -O pmtiles.js https://unpkg.com/pmtiles@3.2.1/dist/pmtiles.js
echo "Arquivos instalados. Confira créditos e abra a página do coletor."
