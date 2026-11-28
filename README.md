# ideashare-key-linux

[![Licencia: MIT](https://img.shields.io/badge/licencia-MIT-blue.svg)](LICENSE) ![Plataforma: Arch Linux](https://img.shields.io/badge/plataforma-Arch%20Linux-1793d1?logo=archlinux&logoColor=white) ![Wayland](https://img.shields.io/badge/Wayland-wlr--screencopy-green)

**Español** · [English](README.en.md)

Proyecta la pantalla de tu laptop con Linux en una pizarra **Huawei IdeaHub** usando la llave USB **Huawei IdeaShare Key**. Funciona en Arch Linux y sus derivadas, también con **Wayland** (Hyprland, Omarchy…), donde el programa oficial de Huawei solo envía una pantalla negra.

> *English summary:* makes the Huawei IdeaShare Key (USB `12d1:f001`) work on Arch-based distros, including Wayland compositors with `wlr-screencopy` (Hyprland, Sway, niri…), where Huawei's own Linux client only sends a black screen. It repackages the official client that ships on the key itself (nothing from Huawei is stored in this repo) and adds a small capture shim, a CLI and an Omarchy bar widget.

> **No está afiliado a Huawei.** Huawei, IdeaShare e IdeaHub son marcas de Huawei Technologies Co., Ltd. Este repositorio **no contiene software de Huawei**: el programa oficial se toma, al compilar, del CD virtual que trae tu propia llave.

<!-- TODO: añadir capturas reales en docs/ (no se pueden generar automáticamente):
![Widget de Omarchy](docs/widget.png)
![Proyección en el IdeaHub](docs/demo.gif)
-->

## En resumen

1. Instalas el paquete una vez (instrucciones abajo).
2. Conectas la llave y ejecutas `ideashare`.
3. Pulsas el botón de la llave: tu pantalla aparece en el IdeaHub. Lo pulsas otra vez para detener.

## Cómo funciona

### La llave

La IdeaShare Key se conecta por USB a la laptop y por Wi‑Fi al IdeaHub. La laptop captura la pantalla, la comprime en video H.264 y se lo pasa a la llave por USB, y la llave lo retransmite a la pizarra. **No usa la red de la laptop.**

Para hacer eso hace falta un programa en la laptop. Huawei lo incluye en un CD virtual dentro de la propia llave, pero solo para Linux de escritorio clásico (paquete `.deb` para Kylin/UOS).

### Por qué el programa oficial sale en negro

El programa de Huawei captura la pantalla con un método antiguo de **X11**: le pide al servidor gráfico "una foto de toda la pantalla".

En **Wayland**, por seguridad, las aplicaciones no pueden fotografiar el escritorio así. Las aplicaciones antiguas corren dentro de **XWayland**, una capa de compatibilidad, y esa capa solo ve sus propias ventanas, no el escritorio. El programa de Huawei pide la foto, recibe un error, y envía video vacío: la pizarra recibe la sesión pero la imagen queda negra.

Desensamblando el programa se ve que trae otro método de captura compatible con Wayland, pero en la versión para PC (x86_64) nunca lo usa.

### La solución: darle la foto por otro camino

Sin modificar ningún archivo de Huawei, este proyecto añade dos piezas pequeñas:

```
 tu pantalla
     │  (1) ideashare-capture la captura de la forma permitida en Wayland
     ▼
 memoria compartida  ── último cuadro, ~30 por segundo
     │  (2) ideashare-preload.so se lo entrega al programa de Huawei
     ▼
 programa de Huawei ──USB──▶ llave ──Wi‑Fi──▶ IdeaHub
 (lo comprime en H.264 como siempre)
```

1. **`ideashare-capture`** captura la pantalla con `wlr-screencopy`, el protocolo de Wayland pensado para eso, y deja el último cuadro en memoria compartida. Solo trabaja mientras estás proyectando.
2. **`ideashare-preload.so`** se carga dentro del programa de Huawei (con `LD_PRELOAD`) y reemplaza solo la función que "toma la foto de la pantalla". Cuando el programa la llama, en vez de recibir un error recibe el cuadro que capturó la pieza 1. El resto del programa no se entera de nada.

El programa de Huawei pide la pantalla con las coordenadas que ve XWayland, que no siempre coinciden con las de Wayland (por ejemplo, si la pantalla de la laptop quedó a la derecha de un monitor que ya no está conectado). El capturador traduce esas coordenadas, así que se proyecta la pantalla correcta aunque tengas varios monitores de distintos tamaños.

### Las demás piezas

| Pieza | Para qué sirve |
|---|---|
| `ideashare` | Comando para abrir y cerrar el programa, ver el estado, elegir qué pantalla proyectar y revisar si tu sistema es compatible. |
| Widget de Omarchy | Icono en la barra que aparece al conectar la llave y muestra si estás proyectando, qué pantalla y a cuántos fps. |
| `PKGBUILD` | Convierte el `.deb` de Huawei en un paquete de Arch, con permisos más seguros (ver [Cambios respecto al `.deb`](#cambios-respecto-al-deb-de-huawei)). |

## Compatibilidad

| Entorno | Estado |
|---|---|
| **Hyprland** (Omarchy y cualquier distro Arch) | ✅ Probado con un IdeaHub real |
| Sway, niri, river, labwc, Wayfire y demás compositores wlroots | 🟡 Debería funcionar (mismo protocolo), sin probar |
| Sesión **X11** (Xfce, i3, KDE/GNOME en X11…) | 🟡 Usa la captura original de Huawei, sin probar |
| **KDE Plasma** o **GNOME** en Wayland | ❌ No ofrecen `wlr-screencopy` ([pendiente](#pendientes)) |
| aarch64 (ARM) | ❌ El CD trae un `.deb` arm64, pero aún no está empaquetado |

Distros: cualquiera basada en Arch (Arch, Omarchy, EndeavourOS, CachyOS, Garuda, Manjaro). El programa de Huawei trae sus propias librerías; lo único que se compila aquí depende de `wayland-client`, `libX11` y `libXrandr`.

Ejecuta `ideashare doctor` para comprobar tu sistema.

## Instalación

Necesitas una distro basada en Arch, `base-devel` y la llave a mano.

1. **Conecta la llave.** Aparece un CD virtual con el programa de Huawei (en Omarchy se monta solo, en `/run/media/$USER/CDROM`).
2. **Compila e instala:**

   ```bash
   git clone https://github.com/Jesus41844/ideashare-key-linux.git
   cd ideashare-key-linux
   makepkg -si
   ```

   El `PKGBUILD` busca el archivo `com.huawei.ideasharekeyapp_7.06.1.01_x86_64.deb` en el CD de la llave o junto al `PKGBUILD`, y comprueba que sea exactamente la versión conocida (sha256). Si lo tienes en otro lugar: `IDEASHARE_DEB=/ruta/al.deb makepkg -si`.

   > **¿Falla por la suma sha256?** Tu llave trae otra versión del `.deb` distinta de la 7.06.1.01, que es la única probada. No fuerces la instalación: abre un [issue](https://github.com/Jesus41844/ideashare-key-linux/issues) con el nombre del archivo y el resultado de `sha256sum` para poder revisar si es compatible.

3. *(Opcional, Omarchy)* **Añade el widget** a la barra:

   ```bash
   ideashare omarchy install
   ```

4. **Empareja la llave** con el IdeaHub si nunca lo has hecho: se enchufa una vez en el propio IdeaHub.

Para instalar un paquete ya compilado usa la ruta completa, por ejemplo `pkexec pacman -U "$PWD"/ideashare-key-bin-*.pkg.tar.zst` (`pkexec` no respeta la carpeta actual).

## Uso

```bash
ideashare                 # abre el programa (también: lanzador de apps → "IdeaShare Key")
ideashare open            # igual que lo anterior
ideashare toggle          # abre o cierra el programa
```

Pulsa el botón de la llave para empezar o detener la proyección.

```bash
ideashare status          # llave, programa, proyección, pantalla y fps
ideashare outputs         # pantallas disponibles
ideashare output HDMI-A-1 # proyectar esa pantalla (se ajusta al tamaño del IdeaHub)
ideashare output auto     # volver a la pantalla principal
ideashare close           # cerrar el programa
ideashare doctor          # diagnóstico
```

Para que el programa se abra solo al pulsar el botón de la llave (deja un servicio en segundo plano):

```bash
systemctl --user enable --now com.huawei.ideasharekey.hid.service
```

### Widget de Omarchy

Aparece solo cuando la llave está conectada o el programa abierto:

- **Clic:** panel con el estado, la pantalla que se proyecta, la resolución, los fps y el tiempo proyectando, más botones para elegir pantalla.
- **Clic derecho:** abre o cierra el programa.
- **Clic central:** pasa a la siguiente pantalla.
- Con el panel abierto: `o` abre/cierra, `s` cambia de pantalla, `r` actualiza.

El icono toma el color de acento del tema mientras proyectas. Para quitarlo: `ideashare omarchy remove`.

### Waybar (otras distros)

```jsonc
"custom/ideashare": {
  "exec": "ideashare status --waybar",
  "return-type": "json",
  "interval": 2,
  "on-click": "ideashare toggle",
  "on-click-middle": "ideashare output auto"
}
```

Clases CSS: `projecting`, `ready` e `idle`. Sin llave ni programa abierto, el módulo se oculta.

## Si sale en negro

1. Comprueba que el paquete instalado es el más reciente: `pacman -Q ideashare-key-bin`. Cierra el programa y vuelve a abrirlo después de actualizar.
2. Ejecuta `ideashare doctor`.
3. Mira los registros de Huawei en `~/.log/com.huawei.ideasharekeyapp/logout/`:
   - `Video.log`: no debería haber errores nuevos de `XGetImage failed`.
   - `MediaProServer.log`: `sendData` debe ser mayor que 0 mientras proyectas.

### Otros problemas frecuentes

| Síntoma | Qué revisar |
|---|---|
| `ideashare status` dice que la llave está en modo *instalador* (`12d1:f000`) | La llave aún no pasó a modo proyección (`12d1:f001`). Desconéctala, espera unos segundos y vuelve a conectarla. Si persiste, ejecuta `ideashare doctor` y adjunta su salida en un issue. |
| El programa no ve la llave o da error de permisos USB | La regla udev usa `uaccess`, que solo vale para la **sesión activa** en el asiento local. Cierra y abre sesión (o reinicia) tras instalar, y comprueba que no estés conectado por SSH. |
| `ideashare doctor` indica `unsupported` | Tu compositor no ofrece `wlr-screencopy` (GNOME y KDE Plasma en Wayland). Ver [Pendientes](#pendientes); mientras tanto, una sesión X11 usa la captura original. |

## Cambios respecto al `.deb` de Huawei

- **Regla udev** con `TAG+="uaccess"`: la llave solo la puede usar el usuario con la sesión activa, en vez de `MODE="0666"` (cualquier usuario).
- **Sin los scripts de instalación de Huawei**, que se ejecutan como root, recorren `/home` copiando y borrando `~/.config` de todos los usuarios y activan servicios para todos.
- **Al desinstalar no se borra** tu configuración.
- `setcap cap_dac_override+ep` se mantiene solo en `IdeaShareKeyAppRvrsCtl`, la pieza de Huawei que crea un ratón y una pantalla táctil virtuales para controlar la laptop desde el IdeaHub. Ese control inverso **no está probado en Wayland** y este proyecto no lo soporta.
- **Sobre `LD_PRELOAD`:** el preload solo se carga en el proceso `IdeaShareKeyApp`, no en el sistema, y reemplaza una única función de captura. Aun así, el cliente de Huawei es software propietario que corre con tus permisos de usuario (y `RvrsCtl` con `cap_dac_override`): instálalo solo si confías en el `.deb` de tu llave.
- La línea de `ideasharekeyapp.sh` que lanza el programa se sustituye por [`scripts/launch-wayland.sh`](scripts/launch-wayland.sh), que arranca el capturador y carga el preload. Ningún binario se modifica.

## Desarrollo

```bash
make -C capture          # compila ideashare-capture y el preload
make -C capture check    # el preload no debe pedir glibc > 2.34 (la que trae el programa de Huawei)

tests/test.sh            # sin la llave: compara lo que recibiría el programa con una captura de grim,
                         # pantalla por pantalla (requiere grim, imagemagick y xrandr)
```

Prueba manual sin la llave, imitando la captura X11 del programa de Huawei:

```bash
gcc -o /tmp/grab-test tests/grab-test.c -lX11 -lXext
/tmp/grab-test /tmp/sin.ppm                    # en Wayland falla, igual que el programa
capture/ideashare-capture &
LD_PRELOAD=$PWD/capture/ideashare-preload.so /tmp/grab-test /tmp/con.ppm
```

## Pendientes

- Publicar el paquete en el **AUR** para simplificar la instalación.
- Captura por **xdg-desktop-portal + PipeWire** para KDE Plasma y GNOME en Wayland.
- Empaquetar el `.deb` **arm64**.
- Sin probar: compositores wlroots distintos de Hyprland, sesiones X11, y varias pantallas o escala ≠ 1 frente a un IdeaHub (solo se probaron con monitores virtuales).
- Pantallas giradas: Hyprland ya entrega la imagen derecha, así que no se rota; en otros compositores podría salir girada. En Hyprland, cambiar **solo** la rotación mientras proyectas puede recortar la imagen hasta reconectar la pantalla.

## Contribuir y reportar pruebas

Sway, niri, river, labwc, Wayfire y las sesiones X11 siguen sin probarse. Si los usas, abre un [issue](https://github.com/Jesus41844/ideashare-key-linux/issues) con tu compositor y versión, el modelo de IdeaHub, la salida de `ideashare doctor` y si la imagen llegó bien: así los paso de 🟡 a ✅. Los pull requests son bienvenidos.

## Licencia

El código de este repositorio es [MIT](LICENSE). El programa de IdeaShare (binarios, librerías, configuración e icono) es software propietario de Huawei y no se distribuye aquí: cada usuario lo obtiene de su propia llave.
