#!/bin/sh
# release/publish.sh: build the downloads (build.sh) and publish them on the repository's Releases page as vVERSION
# (release/VERSION).
#
# The release is tagged at REV, or HEAD as it is when this starts, which must already be on GitHub, as the nativeshvc commit it is built
# with must be. Running it again at the same version replaces that release's files.
#
# Usage: release/publish.sh [--dry-run] [--no-build] [--leave-uncommitted]
#   --dry-run   the notes and the files, nothing published
#   --no-build  publish what is in build/release/dist, which must have been built from that commit (build.sh writes the commit to
#               dist/REV): for files checked before the release
#   --leave-uncommitted  go on when release/ or native/ has changes that are not committed, as when another branch of the
#               work is under way there. The release is built from the commit, so they are not in it: they are named
#   env: REV    the commit to release (default: HEAD): for files that were built and checked before others landed
# It needs the Android key (android_key.sh, once), and Xcode signed in to the team's account, which notarizes the Mac's app.
set -eu
cd "$(dirname "$0")/.."
DRY=0 BUILD=1 LEAVE=0
for a in "$@"; do
    case $a in
        --dry-run) DRY=1 ;;
        --no-build) BUILD=0 ;;
        --leave-uncommitted) LEAVE=1 ;;
        *) echo "publish: unknown argument $a" >&2; exit 2 ;;
    esac
done
die() { echo "publish: $*" >&2; exit 1; }
REV=$(git rev-parse --verify "${REV:-HEAD}^{commit}")   # the commit checked here is the one tagged, whatever lands meanwhile
VERSION=$(git show "$REV:release/VERSION")
TAG=v$VERSION
DIST=build/release/dist
NAME=ChronoTrigger-$VERSION
REPO=https://github.com/jeff-strutb/chronotrigger
set -- "$DIST/$NAME-macOS.zip" "$DIST/$NAME-Windows.zip" "$DIST/$NAME-Linux-x86_64.tar.gz" "$DIST/$NAME-Linux-arm64.tar.gz" \
    "$DIST/$NAME-iOS.ipa" "$DIST/$NAME-Android-arm64.apk" "$DIST/$NAME-Android-x86_64.apk"

if [ $DRY = 0 ]; then
    OPEN=$(git status --porcelain -- release native)
    if [ -n "$OPEN" ]; then
        [ $LEAVE = 1 ] || die "release/ or native/ has uncommitted changes; commit them first"
        printf 'publish: not committed, so not in this release:\n%s\n' "$OPEN" >&2
    fi
    git fetch -q origin
    git merge-base --is-ancestor "$REV" origin/main || die "$REV is not on origin/main; push it first"
fi
[ $BUILD = 0 ] || CLEAN=1 NOTARIZE=1 REV=$REV VERSION=$VERSION release/build.sh
if [ $DRY = 0 ]; then
    BUILT=$(cat $DIST/REV 2>/dev/null || true)
    [ "${BUILT%% *}" = "$REV" ] || die "the files in $DIST are not built from $REV; build them first"
    [ ! -f $DIST/NOT-READY ] || { echo "publish: not to be published:" >&2; cat $DIST/NOT-READY >&2; exit 1; }
    for f in "$@"; do [ -f "$f" ] || die "no $f"; done
    # what is given away is looked at itself, not only what build.sh said of it
    W=$(mktemp -d)
    ditto -x -k "$1" "$W"
    codesign --verify --deep --strict "$W/Chrono Trigger.app" && xcrun stapler validate -q "$W/Chrono Trigger.app" ||
        { rm -rf "$W"; die "the Mac's app is not signed and notarized"; }
    rm -rf "$W"
    SIGNER=${ANDROID_HOME:-$(brew --prefix)/share/android-commandlinetools}/build-tools/35.0.0/apksigner
    for f in "$6" "$7"; do
        "$SIGNER" verify --print-certs "$f" | grep -q 'certificate DN: CN="*Strut B' || die "$f is not signed with the release's key"
    done
fi

NOTES=$(mktemp)
cat > "$NOTES" <<EOF
A native build of **Chrono Trigger** (Super NES, 1995): the whole game as C, compiled for your device, with nothing emulated.

The download is the finished game. The first time you start it, it asks for your own copies of the game, checks them by MD5 and makes its data from them in under a minute. After that you can archive or remove them. They are asked for once: new versions do not ask again. The game's data is copyrighted, so it is not included.

### New in 1.5
- **Phones and tablets run at an even 60 pictures a second**, whatever the screen can do, so motion stays smooth from the first picture to the last.
- **The game takes a lot less of the graphics chip**, with the Cathode Ray filter on or off, and most of all on the overworld.
- **The Cathode Ray filter on 120 Hz displays:** on a computer it draws the picture from the top down as a television's beam does, which keeps motion sharper, and it no longer flashes when a picture comes late. The game checks as it starts whether your computer can do it. To choose for yourself, change \`beam=auto\` to \`on\` or \`off\` in \`settings.txt\`, in the folder with your saves.

### New in 1.4
- **Google Pixel 10 and 11:** the game draws its tiles in another way on these phones, which should end the colored squares, the slowdown and the lockups ([#24]($REPO/issues/24)). It has not been tried on one yet, so please say there how it runs. It installs over a test build and keeps your saves.
- **The Cathode Ray filter is several times faster on phones**, most of all with the touch buttons showing and on the overworld ([#30]($REPO/issues/30)), and its light is steady on 120 Hz displays.
- **The movies no longer make the opening stutter on iPhone** with the filter on: from iOS 16 and macOS 13 they are enlarged on the Neural Engine, where there is one.
- **The movies can be turned off:** Cinematics in the pause screen has Off.
- **Touch:** the stick stays while somebody speaks wherever the party can walk on, so you no longer get stuck on the prison's bridge ([#31]($REPO/issues/31)). Stray pictures no longer show at the top left of nearly square screens.
- In battle, the hands at the other enemies an attack will hit flash again, so you can tell them from the one you aim at ([#32]($REPO/issues/32)).

### New in 1.3
- **The Cathode Ray filter blends dithered colors all the way**, to the edges of a patch and in narrow strips, where a checkerboard was left standing. Writing and thin slanted lines stay sharp.

### New in 1.2
- **The crash on NVIDIA cards with the Cathode Ray filter is fixed** (Linux, [#25]($REPO/issues/25)). If you removed your settings to get back in, you can turn the filter on again.
- **The Cathode Ray filter is drawn anew:** sharper writing, scanlines that stay dark between bright lines, steady scrolling, and smooth shading in the menus' windows.
- The Lavos Core's last scene, the entrance to the Denadoro Mountains, attacks that drain or have no power of their own, and a menu closed while it still opens now do as they should. Thanks to y86.
- In the restored English script, the hand no longer covers answers ([#22]($REPO/issues/22)), and two notices no longer give a wrong number of items ([#26]($REPO/issues/26)).
- With the movies, the first launch tries a slow GPU with a little work before it tests it in full. This may help devices where the game closed at that point ([#23]($REPO/issues/23)).

**1.1 and the Builder 1.0 have been taken down.** In 1.1, turning the Cathode Ray filter on could stop the game on Linux with an NVIDIA card, and it then stopped again at every start. The Builder is replaced by these finished downloads, and the games it made do not have the fixes since. If you have either one, please update. From 1.1, your saves and settings stay, and it does not ask for your files again. From the Builder, see "If you have a game made by the Builder" below.

### Download
- **macOS** (12 or later, Apple silicon and Intel): \`$NAME-macOS.zip\`. Unzip it, move Chrono Trigger to Applications or a folder of your own, and open it. It is signed and notarized.
- **Windows** (10 or later, 64-bit, Direct3D 12 or 11): \`$NAME-Windows.zip\`. Unzip all of it and open \`chronotrigger.exe\`. It is not signed: if SmartScreen stops it, choose More info, then Run anyway.
- **Linux** (Vulkan; GTK 3 for the first launch): \`$NAME-Linux-x86_64.tar.gz\` for PCs and the Steam Deck (glibc 2.27 or later), \`$NAME-Linux-arm64.tar.gz\` for 64-bit ARM (glibc 2.35 or later). Unpack it and open \`chronotrigger\`. Add to Applications, at the end of the setup, puts it in your desktop's menu, where Steam's Add a Non-Steam Game finds it.
- **Android** (8 or later, with Vulkan): \`$NAME-Android-arm64.apk\` for nearly every phone and tablet, \`$NAME-Android-x86_64.apk\` for a 64-bit Intel or AMD processor. Copy it and your files to the device and open it there.
- **iPhone and iPad** (iOS 15 or later): \`$NAME-iOS.ipa\`. It is unsigned: sign and install it with a tool such as AltStore or Sideloadly and your own Apple ID, and put your files in Files. With a free Apple ID it has to be signed again every 7 days; the game's data and your saves stay as long as you use the same Apple ID and do not delete the app.

### What it needs
| Your copy | | MD5 |
|---|---|---|
| Chrono Trigger (USA), ROM of 4 MB | needed | \`a2bc447961e52fd2227baed164f729dc\` |
| Chrono Trigger (Japan), ROM of 4 MB | needed | \`9d56fb54af198d43dcd62550767999df\` |
| Final Fantasy Chronicles (USA, Rev 1), the Chrono Trigger disc, \`.bin\` | adds the movies | \`ea9a248a933657f72641eccb5b372413\` |
| Chrono Trigger (USA) (En,Fr) for the DS, \`.nds\` | adds the restored English script | \`cb379392a800e236f80b55c84f123e99\` |

A ROM with a copier's header (512 bytes more) is taken as well. The two that add something can also be added later: Add Files in the pause screen asks for them at the next start. The game takes about 40 MB, with the movies 330 MB.

### Your saves
- **Windows and Linux:** \`saves\` beside the game, and the game's data in \`data\`. **Mac:** the same two in \`Chrono Trigger Data\`, beside the app. **Phones and tablets:** inside the app.
- Deleting the game's folder, or the app on a phone, deletes them.
- **Updating on Windows and Linux:** unpack this over the folder you have, or start the new one once before you delete the old folder, so that it can copy your saves and data.

### If you have a game made by the Builder
- **Mac, Windows, Linux:** your saves are copied into the game's folder. The first launch asks for your files once.
- **Android:** a game from the Builder was signed with a key of your own, so this one cannot be installed over it. Uninstall the old one first. **That deletes its saves.** From this version on, updates install over it and keep them.
- **iPhone and iPad:** signed with the same Apple ID and bundle identifier it installs over the old one and keeps the saves.

### The game
- **No slowdown, no flicker, no loading,** and no voice taken from the music by a sound effect. Whatever turns, tilts or grows is drawn at the window's own resolution.
- **The picture takes the window's shape**, from 8:7 to 32:9, with new scenery made of the game's own art where a place ends ([how]($REPO/blob/$REV/docs/ct/native/WIDE_VIEW.md)).
- **English and Japanese in one game**, and the restored English script ([what it is]($REPO/blob/$REV/docs/ct/native/RESTORED.md)): the pause screen switches between them at any time.
- **The movies of the PlayStation version**, each frame drawn anew at four times its size as it plays ([how]($REPO/blob/$REV/docs/ct/native/MOVIES.md)).
- **Bugs of the original put right** ([the list]($REPO/blob/$REV/docs/ct/native/ORIGINAL_BUGS.md)).
- **A pause screen** in the game's own look, with a quick save that can be made anywhere, and with every key and button to be changed.
- **A television filter**, Cathode Ray in the pause screen: the picture as a set with a tube shows it.
- **Touch controls** made for the game, on phones and tablets, which are held on their side: what you see is what you touch.

Source: [native/ct/]($REPO/tree/$REV/native/ct), [release/]($REPO/tree/$REV/release).
EOF

if [ $DRY = 1 ]; then
    cat "$NOTES"
    ls -la "$@" || true
    [ ! -f $DIST/NOT-READY ] || { echo "not to be published yet:"; cat $DIST/NOT-READY; }
    rm -f "$NOTES"
    exit 0
fi
if gh release view "$TAG" >/dev/null 2>&1; then
    # the same version again: its tag moves to the source these files are from
    git tag -f "$TAG" "$REV" >/dev/null
    git push -q -f origin "refs/tags/$TAG"
    gh release upload "$TAG" "$@" --clobber
    gh release edit "$TAG" --notes-file "$NOTES"
else
    gh release create "$TAG" "$@" --target "$REV" --title "Chrono Trigger $VERSION" --notes-file "$NOTES"
fi
rm -f "$NOTES"
gh release view "$TAG" --json url -q .url
