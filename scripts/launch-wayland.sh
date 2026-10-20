# [ideashare-key-linux] Reemplaza la línea que lanza IdeaShareKeyApp en el
# ideasharekeyapp.sh de Huawei.
#
# En Wayland el capturador X11 de la app no ve el escritorio (XGetImage sobre la
# raíz de XWayland falla). ideashare-capture captura con wlr-screencopy e
# ideashare-preload.so se lo entrega a la app en lugar de XGetImage/XShmGetImage.
# En una sesión X11 la app se lanza tal cual.
CAPTURE_PRELOAD=""
capture_pid=""
if [ -n "${WAYLAND_DISPLAY}" ]; then
    if /usr/lib/ideashare-key/ideashare-capture --check 2>/dev/null; then
        /usr/lib/ideashare-key/ideashare-capture &
        capture_pid=$!
        CAPTURE_PRELOAD=/usr/lib/ideashare-key/ideashare-preload.so
    else
        notify-send -a "IdeaShare" -u critical "IdeaShare: captura no soportada" \
            "Este compositor no ofrece wlr-screencopy, así que la proyección saldrá en negro. Usa Hyprland, Sway, niri u otro compositor wlroots, o una sesión X11." 2>/dev/null
    fi
fi
LD_PRELOAD="${CAPTURE_PRELOAD}" QT_PLUGIN_PATH="${IDEASHAREKEYAPP_LIBRARY_PATH}" QT_QPA_PLATFORM=xcb ${IDEASHAREKEYAPP_EXECUTABLE_PATH}/IdeaShareKeyApp
[ -n "${capture_pid}" ] && kill "${capture_pid}" 2>/dev/null
