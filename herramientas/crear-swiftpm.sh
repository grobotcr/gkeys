#!/usr/bin/env bash
# Crea G-KEYS.swiftpm (proyecto de app para Swift Playgrounds en el iPad)
# a partir del código de App/, y lo comprime en G-KEYS.swiftpm.zip.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="build/G-KEYS.swiftpm"
VERSION=$(sed -n 's#.*<key>CFBundleShortVersionString</key><string>\(.*\)</string>.*#\1#p' App/Resources/Info.plist)
BUILD=$(sed -n 's#.*<key>CFBundleVersion</key><string>\(.*\)</string>.*#\1#p' App/Resources/Info.plist)

rm -rf build && mkdir -p "$OUT/Resources"
cp App/*.swift "$OUT/"
cp App/Resources/GKeys.sf2 "$OUT/Resources/"
cp -R App/Resources/Assets.xcassets "$OUT/"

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
            path: ".",
            resources: [
                .process("Resources")
            ]
        )
    ]
)
EOF

(cd build && zip -qr G-KEYS.swiftpm.zip G-KEYS.swiftpm)
echo "Listo: build/G-KEYS.swiftpm.zip"
