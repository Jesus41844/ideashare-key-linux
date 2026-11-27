# Maintainer: Jesus De Gracia
#
# Huawei IdeaShare Key en Linux: el cliente oficial de Huawei (que viene en el
# CD-ROM virtual de la propia llave) reempaquetado para Arch, más captura de
# pantalla en Wayland y un widget para la barra de Omarchy.
#
# Los binarios de Huawei NO están en este repositorio. Conecta la llave (monta
# su CD con el .deb) o copia el .deb junto a este PKGBUILD, y ejecuta makepkg -si.
pkgname=ideashare-key-bin
pkgver=7.06.1.01
pkgrel=4
pkgdesc="Huawei IdeaShare Key en Linux: cliente oficial reempaquetado, captura en Wayland y widget para Omarchy"
arch=('x86_64')
url="https://github.com/Jesus41844/ideashare-key-linux"
license=('MIT' 'LicenseRef-Huawei-EULA')
depends=('wayland' 'libx11' 'libxrandr' 'xorg-xwayland' 'libcap' 'psmisc' 'libnotify')
makedepends=('wayland-protocols' 'libx11' 'libxrandr' 'libxext' 'python')
optdepends=('xorg-xinput: mapear la pantalla táctil inversa en sesiones X11'
            'xorg-xrandr: mapear la pantalla táctil inversa en sesiones X11')
options=('!strip' '!debug')
install=packaging/ideashare-key.install

_appdir=opt/apps/com.huawei.ideasharekeyapp
_deb=com.huawei.ideasharekeyapp_${pkgver}_x86_64.deb
_deb_sha256=7f6e7e599d06e3b1c045a5b580f9e0ee34ff51a879dcfc7f95b24d972320b404

# Dónde buscar el .deb: $IDEASHARE_DEB, junto al PKGBUILD o en el CD de la llave
_find_deb() {
  local candidate
  for candidate in "${IDEASHARE_DEB:-}" "$startdir/$_deb" \
    /run/media/"$USER"/*/"$_deb" /media/"$USER"/*/"$_deb" /media/*/"$_deb"; do
    if [[ -n $candidate && -f $candidate ]]; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  return 1
}

prepare() {
  local deb
  if ! deb=$(_find_deb); then
    error "No encuentro $_deb."
    plain "Conecta la IdeaShare Key (monta un CD con el .deb) o copia el .deb junto al PKGBUILD,"
    plain "o indica la ruta con: IDEASHARE_DEB=/ruta/al/archivo.deb makepkg -si"
    return 1
  fi
  msg2 "Usando $deb"
  if ! printf '%s  %s\n' "$_deb_sha256" "$deb" | sha256sum -c --quiet; then
    error "La suma sha256 de $deb no coincide con la versión $pkgver conocida."
    return 1
  fi

  rm -rf deb data repo
  mkdir deb data repo
  bsdtar -xf "$deb" -C deb
  bsdtar -xf deb/data.tar.xz -C data
  cp -r "$startdir"/{capture,scripts,omarchy,packaging,LICENSE} repo/

  # El lanzador de Huawei arranca la app con esta línea; se sustituye por la
  # versión que levanta el capturador de Wayland y precarga el reemplazo de XGetImage.
  local script=data/$_appdir/files/bin/ideasharekeyapp.sh
  grep -q '/IdeaShareKeyApp$' "$script"
  sed -i -e "/\/IdeaShareKeyApp\$/{r repo/scripts/launch-wayland.sh" -e 'd}' "$script"
}

build() {
  make -C repo/capture
  make -C repo/capture check
  python repo/scripts/extract-icon.py "data/$_appdir/files/bin/IdeaShareKeyApp" ideashare-key.png
}

package() {
  # Cliente de Huawei: binarios, librerías y configuración tal cual vienen
  cp -a data/opt "$pkgdir/"

  # Captura en Wayland
  make -C repo/capture DESTDIR="$pkgdir" PREFIX=/usr install

  # Comando, lanzador de escritorio e icono
  install -Dm755 repo/scripts/ideashare "$pkgdir/usr/bin/ideashare"
  ln -s ideashare "$pkgdir/usr/bin/ideasharekey"
  install -Dm644 repo/scripts/ideashare-key.desktop "$pkgdir/usr/share/applications/ideashare-key.desktop"
  install -Dm644 ideashare-key.png "$pkgdir/usr/share/icons/hicolor/256x256/apps/ideashare-key.png"

  # Widget de Omarchy (se activa por usuario con: ideashare omarchy install)
  install -Dm644 -t "$pkgdir/usr/share/ideashare-key/omarchy" repo/omarchy/manifest.json repo/omarchy/Panel.qml

  # Unidades systemd originales (usuario: escucha el botón; sistema: cierra la app al suspender)
  install -Dm644 data/usr/lib/systemd/user/com.huawei.ideasharekey.hid.service \
    "$pkgdir/usr/lib/systemd/user/com.huawei.ideasharekey.hid.service"
  install -Dm644 data/usr/lib/systemd/system/com.huawei.ideasharekey.sleep.service \
    "$pkgdir/usr/lib/systemd/system/com.huawei.ideasharekey.sleep.service"

  # Regla udev propia: acceso solo para el usuario con sesión activa (uaccess), no 0666
  install -Dm644 repo/packaging/70-ideasharekey.rules "$pkgdir/usr/lib/udev/rules.d/70-ideasharekey.rules"

  install -Dm644 repo/LICENSE "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
  install -Dm644 "data/$_appdir/files/config/IdeaShareKey_user_agreement_en.html" \
    "$pkgdir/usr/share/licenses/$pkgname/Huawei-user-agreement.html"
}
