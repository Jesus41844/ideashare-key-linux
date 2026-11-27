# ideashare-key-linux

Usa la **Huawei IdeaShare Key** —la llave USB que proyecta tu pantalla de forma inalámbrica a una pizarra **Huawei IdeaHub**— en Arch Linux, también bajo **Wayland**, con un widget para la barra de **Omarchy**.

> *English summary:* makes the Huawei IdeaShare Key (USB `12d1:f001`) work on Arch-based distros, including Wayland compositors that support `wlr-screencopy` (Hyprland, Sway, niri…), where Huawei's own Linux client only sends a black screen. It repackages the official client that ships on the key itself (nothing from Huawei is stored in this repo), adds a small capture shim, a CLI and an Omarchy bar widget.

> **No está afiliado a Huawei.** Huawei, IdeaShare e IdeaHub son marcas de Huawei Technologies Co., Ltd. Este repositorio **no contiene software de Huawei**: el cliente oficial se toma del CD-ROM virtual que trae la propia llave en el momento de compilar.

## El problema

La llave trae en un CD virtual el cliente oficial (`com.huawei.ideasharekeyapp`, versión 7.06.1.01, empaquetado `.deb` para Kylin/UOS). En Wayland **conecta pero no proyecta**: el IdeaHub recibe la sesión y no llega imagen.

La causa, encontrada desensamblando `libidea_video_vlink.so`: aunque la app incluye un capturador por PipeWire (`DbusScreenCapturer`), en la versión x86_64 `ScreenCaptureNode::Open()` **siempre** crea `X11ScreenCapturer`. Este lee la ventana raíz con `XGetImage`/`XShmGetImage`, y en XWayland esa ventana no contiene el escritorio (`BadMatch`). Resultado: `XGetImage failed!` y cero bytes de video enviados.

## La solución

Sin modificar ningún binario de Huawei:

| Pieza | Qué hace |
|---|---|
| `ideashare-capture` | Captura la pantalla con el protocolo `wlr-screencopy` (~30 fps) y deja el último cuadro en memoria compartida. Solo trabaja mientras la app proyecta. |
| `ideashare-preload.so` | Se carga en la app con `LD_PRELOAD` y sustituye `XGetImage`/`XShmGetImage` **solo sobre la ventana raíz** por el cuadro de Wayland. Usa únicamente funciones de glibc ≤ 2.34, la que trae la app. |
| `ideashare` | Comando para abrir/cerrar la app, ver el estado, elegir pantalla y diagnosticar el sistema. |
| Widget de Omarchy | Icono en la barra que aparece al conectar la llave, con panel de estado (pantalla, resolución, fps, tiempo proyectando). |
| PKGBUILD | Reempaqueta el cliente para Arch con una regla udev más segura y sin los scripts de Huawei que tocan `/home` de todos los usuarios. |

```
pantalla ──wlr-screencopy──▶ ideashare-capture ──memoria compartida──▶ ideashare-preload.so
                                                                          │ (dentro de IdeaShareKeyApp)
                                                                          ▼
                                       IdeaHub ◀──Wi-Fi── llave ◀──USB/RTP── H.264 de Huawei
```

Las coordenadas que pide la app son las de XWayland, que no siempre coinciden con las del compositor (por ejemplo, si la única pantalla quedó en `1920x312`). El capturador las traduce con XRandR, y el preload ajusta la pantalla elegida al tamaño pedido.

## Compatibilidad

| Entorno | Estado |
|---|---|
| **Hyprland** (Omarchy y cualquier distro Arch) | ✅ Probado en Omarchy con un IdeaHub real |
| Sway, niri, river, labwc, Wayfire y demás compositores wlroots | 🟡 Debería funcionar (mismo protocolo `wlr-screencopy`), sin probar |
| Sesión **X11** (Xfce, i3, KDE/GNOME en X11…) | 🟡 Usa el capturador X11 original de Huawei, sin probar |
| **KDE Plasma** o **GNOME** en Wayland | ❌ No ofrecen `wlr-screencopy`; falta un backend por portal + PipeWire ([pendiente](#pendientes)) |
| aarch64 | ❌ El CD trae un `.deb` arm64, pero aún no está empaquetado |

Distros: cualquiera basada en Arch con el repositorio oficial (Arch, Omarchy, EndeavourOS, CachyOS, Garuda, Manjaro). Los binarios de Huawei traen su propio glibc y Qt; lo único compilado aquí se enlaza contra `wayland-client`. En Artix (sin systemd) funciona con elogind, pero las unidades systemd opcionales no aplican.

Ejecuta `ideashare doctor` para comprobar tu sistema.

## Instalación

Requisitos: una distro basada en Arch, `base-devel` y la llave a mano.

1. Conecta la IdeaShare Key. Monta un CD-ROM virtual con el cliente (en Omarchy se monta solo en `/run/media/$USER/CDROM`).
2. Compila e instala:

   ```bash
   git clone https://github.com/Jesus41844/ideashare-key-linux.git
   cd ideashare-key-linux
   makepkg -si
   ```

   El PKGBUILD busca `com.huawei.ideasharekeyapp_7.06.1.01_x86_64.deb` en el CD de la llave o junto al PKGBUILD, y verifica su sha256. También puedes indicar la ruta: `IDEASHARE_DEB=/ruta/al.deb makepkg -si`.

3. *(Omarchy)* Añade el widget a la barra:

   ```bash
   ideashare omarchy install
   ```

4. La llave tiene que estar emparejada con el IdeaHub: se enchufa una vez en el propio IdeaHub.

## Uso

```bash
ideashare            # abre la app (también: lanzador → "IdeaShare Key")
```

Pulsa el botón de la llave para empezar o detener la proyección.

```bash
ideashare status          # llave, app, proyección, pantalla y fps
ideashare outputs         # pantallas disponibles
ideashare output HDMI-A-1 # proyectar esa pantalla (se escala si hace falta)
ideashare output auto     # volver a la pantalla principal
ideashare close           # cerrar la app
ideashare doctor          # diagnóstico
```

Para que la app se abra sola al pulsar el botón de la llave (deja un servicio en segundo plano):

```bash
systemctl --user enable --now com.huawei.ideasharekey.hid.service
```

### Widget de Omarchy

Aparece solo cuando la llave está conectada o la app abierta:

- **Clic:** panel con el estado, la pantalla que se proyecta, la resolución, los fps y el tiempo proyectando, más los botones para elegir pantalla.
- **Clic derecho:** abre o cierra la app.
- **Clic central:** pasa a la siguiente pantalla.
- Con el panel abierto: `o` abre/cierra, `s` cambia de pantalla, `r` actualiza.

El icono se resalta con el color de acento del tema mientras proyectas. Para quitarlo: `ideashare omarchy remove`.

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

Clases CSS: `projecting`, `ready` e `idle`. Sin llave ni app, el módulo se oculta.

## Cambios respecto al `.deb` de Huawei

- **Regla udev** con `TAG+="uaccess"`: acceso solo para el usuario con sesión activa, en vez de `MODE="0666"` para todos.
- **Sin los scripts de mantenedor** que recorren `/home` copiando y borrando `~/.config` de todos los usuarios, y que activan servicios para todos ellos.
- **Al desinstalar no se borra** tu configuración.
- Se conserva `setcap cap_dac_override+ep` solo en `IdeaShareKeyAppRvrsCtl`. Lo necesita para crear la pantalla táctil virtual en `/dev/uinput` (controlar el PC tocando el IdeaHub).
- La línea de `ideasharekeyapp.sh` que lanza la app se sustituye por [`scripts/launch-wayland.sh`](scripts/launch-wayland.sh). Ningún binario se modifica.

## Desarrollo

```bash
make -C capture          # compila ideashare-capture y el preload
make -C capture check    # verifica que el preload no pida glibc > 2.34

tests/test.sh            # cada pantalla contra grim, sin la llave (grim, imagemagick, xrandr)

# Prueba manual sin la llave: imita al capturador X11 de la app
gcc -o /tmp/grab-test tests/grab-test.c -lX11 -lXext
/tmp/grab-test /tmp/sin.ppm                    # en Wayland falla, igual que la app
capture/ideashare-capture &
LD_PRELOAD=$PWD/capture/ideashare-preload.so /tmp/grab-test /tmp/con.ppm
```

Logs del cliente de Huawei: `~/.log/com.huawei.ideasharekeyapp/logout/`. Busca `XGetImage failed` en `Video.log`, y `sendData` en `MediaProServer.log`: debe ser mayor que 0 mientras proyectas.

## Pendientes

- Backend por **xdg-desktop-portal + PipeWire** para KDE Plasma y GNOME en Wayland.
- Empaquetar el `.deb` **arm64**.
- Mapear la **pantalla táctil inversa** al monitor correcto en Wayland (el script de Huawei solo lo hace en X11).
- Sin probar: compositores wlroots distintos de Hyprland, sesiones X11, y varias pantallas o escala ≠ 1 frente a un IdeaHub (solo con monitores virtuales).
- Pantallas giradas: no se rota la imagen porque Hyprland ya la entrega derecha; en otros compositores puede salir girada. En Hyprland, cambiar **solo** la rotación con la sesión abierta puede recortar la imagen hasta reconectar la pantalla.

## Licencia

El código de este repositorio es [MIT](LICENSE). El cliente de IdeaShare (binarios, librerías, configuración e icono) es software propietario de Huawei. No se distribuye aquí: cada usuario lo obtiene de su propia llave.
