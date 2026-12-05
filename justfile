#!/usr/bin/env just --justfile

device := "OTA"
config := "localbytes-plug32.yaml"

set windows-shell := ["pwsh", "-NoLogo", "-NoProfile", "-Command"]
export TZ := "Etc/UTC"

default:
    @just --list

lint config=config:
    uv run yamllint .
    uv run esphome config {{config}}

build config=config:
    uv run esphome compile {{config}}

run device=device config=config:
    uv run esphome run {{config}} --device {{device}}

logs device=device config=config:
    uv run esphome logs {{config}} --device {{device}}

clean config=config:
    uv run esphome clean {{config}}
