"""Prepare an isolated, pinned MeshCore tree and generate site-specific flags."""
import argparse
from pathlib import Path
import re
import secrets
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent
TREE = ROOT / "MeshCore"
REV = (ROOT / "UPSTREAM").read_text().strip()
UPSTREAM = "https://github.com/meshcore-dev/MeshCore.git"


def run(*args):
    subprocess.run(["git", "-c", "core.autocrlf=false", *args], cwd=TREE, check=True)


def prepare():
    # A previous build may contain local changes: never reset or overwrite it.
    if TREE.exists():
        marker = TREE / ".meshtalk-base"
        if not marker.is_file() or marker.read_text().strip() != REV:
            raise SystemExit("Use uma pasta nova para esta versão.")
        return
    TREE.mkdir()
    run("init", "-q")
    run("fetch", "--depth=1", UPSTREAM, REV)
    run("checkout", "--detach", REV)
    run("apply", "--check", "../meshcore.patch")
    run("apply", "../meshcore.patch")
    shutil.copytree(ROOT / "overlay", TREE, dirs_exist_ok=True)
    (TREE / ".meshtalk-base").write_text(REV)


def configure(freq, gateway):
    if not re.fullmatch(r"[0-9]{3,4}(\.[0-9]{1,6})?", freq) or not 150 <= float(freq) <= 2500:
        raise ValueError("Use frequência em MHz, com ponto decimal.")
    if gateway and (not re.fullmatch("[a-fA-F0-9]{64}", gateway) or not int(gateway, 16)):
        raise ValueError("Use a chave pública do Heltec: 64 dígitos hexadecimais.")
    local = ROOT / ".local"
    local.mkdir(mode=0o700, exist_ok=True)
    password = local / "admin.txt"
    if not password.exists():
        with password.open("x", encoding="ascii") as stream:
            stream.write(secrets.token_hex(7))
        password.chmod(0o600)
    admin = password.read_text().strip()
    if not re.fullmatch("[a-f0-9]{14}", admin):
        raise ValueError("Senha inicial local inválida.")
    pin = local / "ble.txt"
    if not pin.exists():
        with pin.open("x", encoding="ascii") as stream:
            stream.write(str(100000 + secrets.randbelow(900000)))
        pin.chmod(0o600)
    code = pin.read_text().strip()
    if not re.fullmatch("[1-9][0-9]{5}", code):
        raise ValueError("PIN BLE inválido.")
    template = (ROOT / "platformio.template.ini").read_text(encoding="utf-8")
    if not gateway:
        template = template.split("[env:MeshTalk_T1000E_tracker_ble]")[0]
    config = template.replace("@FREQ@", freq).replace("@GATEWAY@", gateway.upper())
    (TREE / "platformio.local.ini").write_text(config, encoding="utf-8")
    (TREE / "meshtalk-repeater.h").write_text(
        '#pragma once\n#undef ADMIN_PASSWORD\n#define ADMIN_PASSWORD "' + admin + '"\n')
    (TREE / "meshtalk-tracker.h").write_text(
        '#pragma once\n#undef BLE_PIN_CODE\n#define BLE_PIN_CODE ' + code + '\n')
    print("Heltec pronto para compilar. Senha inicial: .local/admin.txt (somente instalação limpa).")
    if gateway:
        print("T1000-E pronto para compilar. PIN inicial: .local/ble.txt. Confira os contatos após gravar.")
    else:
        print("Após instalar o Heltec, repita com --gateway CHAVE_PUBLICA_DO_HELTEC.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--freq", required=True, help="Frequência local em MHz, com ponto")
    parser.add_argument("--gateway", default="", help="Chave pública completa do repetidor")
    args = parser.parse_args()
    try:
        if args.gateway and not re.fullmatch("[a-fA-F0-9]{64}", args.gateway):
            raise ValueError("Chave pública inválida: use 64 dígitos hexadecimais.")
        prepare()
        configure(args.freq, args.gateway)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        raise SystemExit(f"Falha: {exc}. Se a preparação foi interrompida, renomeie MeshCore e tente de novo.")
