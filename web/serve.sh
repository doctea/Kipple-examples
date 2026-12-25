#!/usr/bin/env bash
# Serve web/dist on http://localhost:8000/ (browsers won't load WebAssembly from file:// pages).
cd "$(dirname "$0")/dist" && exec python3 -m http.server 8000
