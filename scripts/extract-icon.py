#!/usr/bin/env python3
"""Extrae el icono de la app (primer PNG cuadrado de 256x256 embebido en el binario).

El icono es de Huawei, por eso no se distribuye en el repositorio: se saca del
binario que cada usuario obtiene de su propia llave al compilar el paquete.

Uso: extract-icon.py <IdeaShareKeyApp> <salida.png>
"""
import struct
import sys

PNG_SIG = b"\x89PNG\r\n\x1a\n"


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 1
    data = open(sys.argv[1], "rb").read()
    pos = data.find(PNG_SIG)
    while pos != -1:
        width, height = struct.unpack(">II", data[pos + 16 : pos + 24])
        if width == height == 256:
            end = data.index(b"IEND", pos) + 8
            with open(sys.argv[2], "wb") as out:
                out.write(data[pos:end])
            return 0
        pos = data.find(PNG_SIG, pos + 1)
    print("extract-icon: no se encontró un icono de 256x256", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
