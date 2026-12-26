#!/usr/bin/env bash
# Draws the PNG of every SVG again. The build only reads the PNGs. Needs rsvg-convert (librsvg).
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/Textures"
for picture in */*.svg; do
	rsvg-convert "$picture" -o "${picture%.svg}.png"
done
