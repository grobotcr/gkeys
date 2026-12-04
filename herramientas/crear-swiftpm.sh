#!/usr/bin/env bash
# Crea G-KEYS.swiftpm (proyecto de app para Swift Playgrounds en el iPad)
# a partir del código de App/, y lo comprime en G-KEYS.swiftpm.zip.
# Uso: bash herramientas/crear-swiftpm.sh [carpeta con tus SF2]
# Los SF2 se copian solo al paquete; no se suben al repositorio.
set -euo pipefail
SONIDOS="${1:-}"
cd "$(dirname "$0")/.."

OUT="build/G-KEYS.swiftpm"
VERSION=$(sed -n 's#.*<key>CFBundleShortVersionString</key><string>\(.*\)</string>.*#\1#p' App/Resources/Info.plist)
BUILD=$(sed -n 's#.*<key>CFBundleVersion</key><string>\(.*\)</string>.*#\1#p' App/Resources/Info.plist)

# El paquete no incluye sonidos de fábrica: solo los SF2 de la carpeta indicada.
rm -rf build && mkdir -p "$OUT"
cp App/*.swift "$OUT/"
cp -R App/Resources/Assets.xcassets "$OUT/"
RESOURCES=""
if [ -n "$SONIDOS" ]; then
  mkdir -p "$OUT/Resources/Sonidos"
  find "$SONIDOS" -maxdepth 1 -iname '*.sf2' -exec cp {} "$OUT/Resources/Sonidos/" \;
  echo "Sonidos incluidos: $(ls "$OUT/Resources/Sonidos" | wc -l)"
  RESOURCES='
            resources: [
                .process("Resources")
            ]'
else
  echo "Sin sonidos incluidos"
fi

cat > "$OUT/Package.swift" <<EOF
// swift-tools-version: 5.9
import PackageDescription
import AppleProductTypes

let package = Package(
    name: "G-KEYS",
    platforms: [
        .iOS("17.0")
    ],
    products: [
        .iOSApplication(
            name: "G-KEYS",
            targets: ["AppModule"],
            bundleIdentifier: "app.gkeys.live.GKeys",
            teamIdentifier: "",
            displayVersion: "${VERSION}",
            bundleVersion: "${BUILD}",
            appIcon: .asset("AppIcon"),
            accentColor: .presetColor(.teal),
            supportedDeviceFamilies: [
                .pad
            ],
            supportedInterfaceOrientations: [
                .landscapeRight,
                .landscapeLeft,
                .portrait,
                .portraitUpsideDown(.when(deviceFamilies: [.pad]))
            ]
        )
    ],
    targets: [
        .executableTarget(
            name: "AppModule",
            path: "."${RESOURCES:+,}${RESOURCES}
        )
    ]
)
EOF

(cd build && zip -qr -1 G-KEYS.swiftpm.zip G-KEYS.swiftpm)
echo "Listo: build/G-KEYS.swiftpm.zip"
