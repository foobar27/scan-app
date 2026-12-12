# Maintainer: Sebastien
pkgname=scan-app
pkgver=0.1.0
pkgrel=1
pkgdesc="KDE/Qt6 letter scanner for Canon LiDE 400 with speculative OCR, PDF/A-2b, and WebDAV upload"
arch=('x86_64')
url="https://localhost/scan-app"
license=('MIT')
depends=(
    'ksanecore'
    'qt6-base'
    'tesseract'
    'tesseract-data-deu'
    'tesseract-data-fra'
    'tesseract-data-eng'
    'ghostscript'
)
makedepends=(
    'cmake'
    'ninja'
    'gcc'
)

build() {
    cmake -S "$startdir" -B "$srcdir/build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DSCAN_APP_REQUIRE_KSANECORE=ON
    cmake --build "$srcdir/build"
}

check() {
    ctest --test-dir "$srcdir/build" --output-on-failure
}

package() {
    DESTDIR="$pkgdir" cmake --install "$srcdir/build"
}
