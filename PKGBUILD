pkgname=ouchgui
pkgver=0.1.0
pkgrel=1
pkgdesc="Lightweight GTK4 graphical interface for ouch"
arch=('x86_64')
url="https://github.com"
license=('GPL-3.0-or-later')
depends=('gtk4' 'ouch')
makedepends=('clang' 'gcc' 'pkgconf')

build() {
    cd "$startdir"
    clang -O2 main.c -o ouchgui $(pkg-config --cflags --libs gtk4)
    strip ouchgui
}

package() {
    cd "$startdir"
    install -Dm755 ouchgui "$pkgdir/usr/bin/ouchgui"

    install -dm755 "$pkgdir/usr/share/applications"
    cat << 'EOF' > "$pkgdir/usr/share/applications/ouchgui.desktop"
[Desktop Entry]
Name=OuchGUI
Comment=Graphical interface for ouch archive utility
Exec=ouchgui
Icon=package-x-generic
Terminal=false
Type=Application
Categories=Utility;Archiving;Compression;
EOF
    chmod 644 "$pkgdir/usr/share/applications/ouchgui.desktop"
}
