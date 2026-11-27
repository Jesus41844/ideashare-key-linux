#!/bin/bash
# Prueba sin la llave: para cada pantalla, lo que recibiría la app (capturador +
# preload, pidiendo su área X11) debe coincidir con lo que ve grim.
#   make -C capture && tests/test.sh      (requiere grim, imagemagick y xrandr)
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
export ISF_PATH=$tmp/frame
capture/ideashare-capture 2>/dev/null &
pid=$!
trap 'kill $pid 2>/dev/null; rm -rf "$tmp"' EXIT
gcc -o "$tmp/grab" tests/grab-test.c -lX11 -lXext
sleep 2

grab() { LD_PRELOAD=$PWD/capture/ideashare-preload.so "$tmp/grab" "$@" >/dev/null; }
rmse() { { magick compare -metric RMSE "$1" "$2" null: 2>&1 || true; } | sed 's/.*(\(.*\)).*/\1/'; }

fail=0
while read -r name w h x y; do
    grab "$tmp/app.ppm" "$w" "$h" "$x" "$y"
    sleep 0.5 # el primer cuadro puede ser aún de la pantalla anterior
    grab "$tmp/app.ppm" "$w" "$h" "$x" "$y"
    grim -c -o "$name" "$tmp/grim.png"
    e=$(rmse "$tmp/app.ppm" "$tmp/grim.png")
    if awk -v e="$e" 'BEGIN { exit !(e ~ /^[0-9]/ && e < 0.08) }'; then r=ok; else r=FALLA fail=1; fi
    echo "$r  $name ${w}x${h}+$x+$y  error=$e"
    # Un tamaño que no es el de la pantalla se escala: nunca debe salir negro
    grab "$tmp/otro.ppm" 800 600 "$x" "$y"
    max=$(magick "$tmp/otro.ppm" -format '%[fx:maxima]' info:)
    if [[ $max == 0 ]]; then echo "FALLA  $name a 800x600 sale negro"; fail=1; fi
done < <(xrandr --listmonitors 2>/dev/null | awk 'NR > 1 { split($3, g, /[\/x+]/); print $4, g[1], g[3], g[5], g[6] }')
exit $fail
