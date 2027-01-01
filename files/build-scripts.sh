#!/usr/bin/env bash
# Compiles src/Game/UCRevivedPatch and packs the pictures of src/Game/UCRevivedGlyphs with the native UCC
# against the original script packages, which are only read. Usage: build-scripts.sh [ASSETS_DIR]
# [RUNTIME_SYSTEM_DIR]. The results are build/scripts/System/{UCRevivedPatch,UCRevivedGlyphs}.u;
# with a runtime directory they are also installed there.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${AVARIS_BUILD_DIR:-$root/build/linux}"
# What unpack-disc.sh has made, else the original data next to the repository.
content="$root/assets/content"
[[ -f "$content/System/Core.u" ]] || content="$root/../Avaris-UC2004"
assets_dir="$(realpath -- "${1:-${AVARIS_ASSETS_DIR:-$content}}")"
runtime_system="${2:+$(realpath -- "$2")}"
package=UCRevivedPatch
glyphs=UCRevivedGlyphs
glyph_config="$root/src/Game/Config/ButtonGlyphs.ini"
font_files=("$root/src/Game/Config/Fonts.ini" "$root/src/Game/Config/Shapes.ini" "$root/src/Assets/"{Michroma-Regular,Tektur-SemiBold}.ttf)
stage="$root/build/scripts"
output="$stage/System/$package.u"
glyph_output="$stage/System/$glyphs.u"

install_packages() {
	[[ -n "$runtime_system" ]] || return 0
	cp -f -- "$output" "$glyph_output" "$runtime_system/"
	# Changes in the runtime directory last until this one changes.
	cp -u -- "$glyph_config" "${font_files[@]}" "$runtime_system/"
	# The translations stand beside those of the original game, which are only read.
	local texts="$runtime_system/Localization" original
	if [[ -L "$texts" ]]; then
		original="$(realpath -- "$texts")"
		rm -- "$texts"
		cp -rs -- "$original" "$texts"
	fi
	cp -r --remove-destination -- "$root/src/Game/Localization" "$runtime_system/"
	# Runtime directories created before the package existed still open the original menus.
	if ! grep -qi '^MainMenuClass=' "$runtime_system/Default.ini"; then
		sed -i "s/^\[Engine\.GameEngine\]\r\?$/&\nMainMenuClass=$package.RevivedMainMenu/" "$runtime_system/Default.ini"
	fi
	if grep -qi '^GUIController=GUI\.GUIController' "$runtime_system/Default.ini"; then
		sed -i "s/^GUIController=GUI\.GUIController/GUIController=$package.RevivedGUIController/I" "$runtime_system/Default.ini"
		printf '\n[%s.RevivedGUIController]\nMenuMouseSens=1.000000\nJoyDeadZone=0.900000\nbIgnoreTeaser=True\n' "$package" >> "$runtime_system/Default.ini"
	fi
	if ! grep -qi "^;*ServerActors=$package\.RevivedServerQuery" "$runtime_system/Default.ini"; then
		sed -i "s/^\[Engine\.GameEngine\]\r\?$/&\nServerActors=$package.RevivedServerQuery/" "$runtime_system/Default.ini"
	fi
	sed -i "s/^Console=Engine\.Console\b/Console=$package.RevivedConsole/I" "$runtime_system/Default.ini"
	# The key for dodges, once, unless it has another use.
	local ini
	for ini in "$runtime_system"/{DefUser,User}.ini; do
		if [[ -f "$ini" ]] && ! grep -qi "^\[$package\.RevivedPlayerInput\]" "$ini"; then
			sed -i "s/^LShift=\(\r\?\)$/LShift=DirectionalDodge\1/I" "$ini"
			printf '\n[%s.RevivedPlayerInput]\nbDoubleTapDodge=True\nDoubleTapTime=0.250000\n' "$package" >> "$ini"
		fi
	done
}

if [[ ! -x "$build_dir/System/UCC" ]]; then
	"$root/build.sh"
fi
# Two games may be started at once.
mkdir -p "$root/build"
exec 9> "$root/build/scripts.lock"
flock 9
if [[ -f "$output" && -f "$glyph_output" && -z "$(find "$root/src/Game/$package" "$root/src/Game/$glyphs" "$glyph_config" "$build_dir/System/UCC" -newer "$output" -print -quit)" ]]; then
	install_packages
	exit 0
fi
rm -rf -- "$stage"
mkdir -p "$stage/System"
ln -s "$root/src/Game/$package" "$stage/$package"
python3 "$root/src/Game/$glyphs/prepare.py" "$stage/$glyphs"
for directory in Animations Maps Music Sounds StaticMeshes Textures; do
	[[ ! -d "$assets_dir/$directory" ]] || ln -s "$assets_dir/$directory" "$stage/$directory"
done
ln -s "$assets_dir"/System/*.u "$stage/System/"
ln -s "$assets_dir/System/Localization" "$stage/System/Localization"
cp "$assets_dir"/System/*.ini "$stage/System/"
cp "$root"/src/Game/Config/{Default,DefUser}.ini "$stage/System/"
cp "$build_dir"/System/UCC "$build_dir"/System/{Core,Engine,IpDrv,UWeb,UnrealGame,UCGameplay,UCElements,GUI}.so "$stage/System/"
cd "$stage/System"
for name in "$glyphs" "$package"; do
	log="ucc-make-$name.log"
	if ! ./UCC make -PACKAGE="$name" -nohomedir > "$log" 2>&1 || [[ ! -f "$name.u" ]]; then
		grep -E 'Error|Critical|Failure' "$log" >&2 || tail -n 20 "$log" >&2
		printf 'Compiling %s failed, see %s\n' "$name" "$stage/System/$log" >&2
		exit 1
	fi
done
install_packages
