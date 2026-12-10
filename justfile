#!/usr/bin/env just --justfile

device := "OTA"
config := "localbytes-plug32.yaml"

set windows-shell := ["pwsh", "-NoLogo", "-NoProfile", "-Command"]
export TZ := "Etc/UTC"

default:
    @just --list

[arg("config", long, short)]
lint config=config:
    uv run ty check scripts
    uv run yamllint .
    uv run python scripts/check_key_order.py
    uv run esphome --quiet config {{config}}
    @echo "Configuration is valid"

[arg("config", long, short)]
build config=config *args:
    uv run esphome compile {{config}} {{args}}

[arg("config", long, short)]
[arg("device", long, short)]
run device=device config=config *args:
    uv run esphome run {{config}} --device {{device}} {{args}}

[arg("config", long, short)]
[arg("device", long, short)]
logs device=device config=config *args:
    uv run esphome logs {{config}} --device {{device}} {{args}}

[arg("config", long, short)]
clean config=config *args:
    uv run esphome clean {{config}} {{args}}
