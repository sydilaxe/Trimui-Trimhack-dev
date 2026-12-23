#!/bin/sh
# The self-update end to end, without the internet (make update-test; CI runs it). As in
# Conduit, Columbia Street, RadioScan, Jaffedrone and TrimFX.
#
# tools/fake_github.py serves a v9.9.9 release the way GitHub does: the API's JSON, a
# ~1000-character signed redirect, then the MustardOS package (.muxapp, a zip).
# build/trimhack_update installs it over an older app folder, as the game does on "Update".
# First, the same release with a damaged zip must fail and leave the folder as it was.
set -eu

T=build/update-test
PORT=${PORT:-8767}
rm -rf $T
mkdir -p "$T/rel/Trimhack/glyph" "$T/rel/Trimhack/sounds" "$T/rel/Trimhack/save" $T/bad \
    $T/app/save $T/app/dumplog $T/app/sounds

# the release: the launchers, a binary, data, a sound, the glyph in its folder, and player files
# that must never reach the player's folder
R="$T/rel/Trimhack"
cp package/launch.sh package/mux_launch.sh package/cacert.pem package/sysconf "$R/"
cp package/sounds.txt "$R/sounds/"
cp package/glyph/trimhack.svg "$R/glyph/"
cp build/trimhack_update "$R/trimhack"
head -c 300000 /dev/urandom > "$R/nhdat"
echo theirs > "$R/.nethackrc"
echo theirs > "$R/trimhack.cfg"
echo theirs > "$R/record"
echo theirs > "$R/save/slot1"
Z=Trimhack-mustardos.muxapp
(cd $T/rel && zip -qr $Z "Trimhack")

# the device's folder: an older version, the player's saves, scores, options, settings and log,
# and game data that's already the same as the release's (dated 2001, so we can tell it's left alone)
A=$T/app
cp package/cacert.pem $A/
echo old > $A/mux_launch.sh
echo old > $A/trimhack
echo old > $A/launch.sh
echo old > $A/sounds/sounds.txt
echo mine > $A/.nethackrc
echo mine > $A/trimhack.cfg
echo mine > $A/record
echo mine > $A/logfile
echo mine > $A/xlogfile
echo mine > $A/log.txt
echo mine > $A/save/slot1
echo mine > $A/save/slot1.info
echo mine > $A/save/slot4
echo mine > $A/dumplog/Hero-1.txt
cp "$R/nhdat" $A/
touch -t 200101010000 $A/nhdat

# the same release with its zipped binary damaged (the CRC check must catch it)
cp $T/rel/$Z $T/bad/
off=$(python3 -c '
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1]); i = z.getinfo("Trimhack/trimhack")
print(i.header_offset + 30 + len(i.filename) + len(i.extra) + i.compress_size // 2)' $T/bad/$Z)
printf 'XXXXXXXX' | dd of=$T/bad/$Z bs=1 seek="$off" conv=notrunc 2>/dev/null

python3 tools/fake_github.py $T/rel --port $PORT --tag v9.9.9 --asset $Z &
good=$!
python3 tools/fake_github.py $T/bad --port $((PORT + 1)) --tag v9.9.9 --asset $Z &
bad=$!
trap 'kill $good $bad 2>/dev/null || true' EXIT
for i in $(seq 1 50); do
    curl -s -o /dev/null http://127.0.0.1:$PORT/latest.json && curl -s -o /dev/null http://127.0.0.1:$((PORT + 1))/latest.json && break
    sleep 0.1
done

fail() { echo "update test: $*" >&2; exit 1; }

cp -r $A $T/before
# without its CA certificates the app can't tell whose server it is: HTTPS must not open at all
mkdir -p $T/nocert
if out=$(TRIMHACK_UPDATE_API=https://127.0.0.1:$PORT/latest.json build/trimhack_update $T/nocert 2>&1); then
    fail "HTTPS opened without CA certificates"
fi
echo "$out" | grep -q "no CA certificates" || fail "HTTPS without CA certificates: $out"
echo "update test: no CA certificates, no HTTPS"

if TRIMHACK_UPDATE_API=http://127.0.0.1:$((PORT + 1))/latest.json build/trimhack_update $A; then
    fail "a damaged zip was installed"
fi
diff -r $T/before $A >/dev/null || fail "a failed update changed the app folder"
echo "update test: a damaged zip is refused and changes nothing"

TRIMHACK_UPDATE_API=http://127.0.0.1:$PORT/latest.json build/trimhack_update $A
cmp -s $A/trimhack "$R/trimhack" || fail "the binary wasn't replaced"
test -x $A/trimhack || fail "the binary isn't executable"
cmp -s $A/launch.sh "$R/launch.sh" || fail "launch.sh wasn't replaced"
cmp -s $A/mux_launch.sh "$R/mux_launch.sh" || fail "mux_launch.sh wasn't replaced"
test -x $A/mux_launch.sh || fail "mux_launch.sh isn't executable"
cmp -s $A/sounds/sounds.txt "$R/sounds/sounds.txt" || fail "sounds/sounds.txt wasn't replaced"
cmp -s $A/glyph/trimhack.svg "$R/glyph/trimhack.svg" || fail "the glyph's folder wasn't made"
for f in .nethackrc trimhack.cfg record logfile xlogfile log.txt save/slot1 save/slot1.info save/slot4 \
         dumplog/Hero-1.txt; do
    test "$(cat $A/$f)" = mine || fail "the player's $f was overwritten"
done
test "$(date -r $A/nhdat +%Y)" = 2001 || fail "an unchanged file was rewritten"
test -z "$(find $A -name '*.new')" || fail ".new files were left behind"
echo "update test: installed v9.9.9 over an older version, kept the saves, scores, options, settings and log, skipped the unchanged data"
