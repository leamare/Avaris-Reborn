#!/usr/bin/env bash
# Compiles src/UCRevivedPatch with the native UCC against the original script packages, which are
# only read. Usage: build-scripts.sh ASSETS_DIR [RUNTIME_SYSTEM_DIR]. The result is
# build/scripts/System/UCRevivedPatch.u; with a runtime directory it is also installed there.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${AVARIS_BUILD_DIR:-$root/build/linux}"
assets_dir="$(realpath -- "${1:-${AVARIS_ASSETS_DIR:-$root/../Avaris-UC2004}}")"
runtime_system="${2:+$(realpath -- "$2")}"
package=UCRevivedPatch
stage="$root/build/scripts"
output="$stage/System/$package.u"

install_package() {
	[[ -n "$runtime_system" ]] || return 0
	cp -f -- "$output" "$runtime_system/$package.u"
	# Runtime directories created before the package existed still open the original menu.
	if ! grep -qi '^MainMenuClass=' "$runtime_system/Default.ini"; then
		sed -i "s/^\[Engine\.GameEngine\]\r\?$/&\nMainMenuClass=$package.RevivedMainMenu/" "$runtime_system/Default.ini"
	fi
}

if [[ ! -x "$build_dir/System/UCC" ]]; then
	CC="${CC:-clang}" CXX="${CXX:-clang++}" "$root/build.sh"
fi
if [[ -f "$output" && -z "$(find "$root/src/$package" "$build_dir/System/UCC" "$build_dir/System/Editor.so" -newer "$output" -print -quit)" ]]; then
	install_package
	exit 0
fi
rm -rf -- "$stage"
mkdir -p "$stage/System"
ln -s "$root/src/$package" "$stage/$package"
for directory in Animations Maps Music Sounds StaticMeshes Textures; do
	[[ ! -d "$assets_dir/$directory" ]] || ln -s "$assets_dir/$directory" "$stage/$directory"
done
ln -s "$assets_dir"/System/*.u "$stage/System/"
ln -s "$assets_dir/System/Localization" "$stage/System/Localization"
cp "$assets_dir"/System/*.ini "$stage/System/"
cp "$root/src/System/Default.ini" "$stage/System/Default.ini"
cp "$build_dir"/System/UCC "$build_dir"/System/{Core,Engine,Editor,IpDrv,UWeb,UnrealGame,UCGameplay,UCElements,GUI}.so "$stage/System/"
cd "$stage/System"
if ! ./UCC make -PACKAGE="$package" -nohomedir > ucc-make.log 2>&1 || [[ ! -f "$output" ]]; then
	grep -E 'Error|Critical|Failure' ucc-make.log >&2 || tail -n 20 ucc-make.log >&2
	printf 'Compiling %s failed, see %s\n' "$package" "$stage/System/ucc-make.log" >&2
	exit 1
fi
install_package
