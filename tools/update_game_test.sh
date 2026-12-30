#!/bin/sh
# The self-update from inside the game, against tools/fake_github.py (make update-game-test).
#  1. The slot screen offers "Update to v9.9.9" once the background check finds it; choosing it
#     installs the release and the game exits 75 (launch.sh then starts the new version).
#  2. In a game, START > Check for updates saves the game first, then exits 75.
set -eu
T=build/update-game-test
PORT=${PORT:-8769}
rm -rf $T
mkdir -p $T/rel/Trimhack
make -s gamedir DEST=$T/app
cp build/desktop/trimhack $T/app/
# the release: the same game, with a file to show it was installed
cp -r $T/app/. $T/rel/Trimhack/
rm -rf $T/rel/Trimhack/save $T/rel/Trimhack/.nethackrc
echo 9.9.9 > $T/rel/Trimhack/VERSION
(cd $T/rel && zip -qr Trimhack-mustardos.muxapp Trimhack)
python3 tools/fake_github.py $T/rel --port $PORT --tag v9.9.9 --asset Trimhack-mustardos.muxapp &
srv=$!
trap 'kill $srv 2>/dev/null || true' EXIT
for i in $(seq 1 50); do curl -s -o /dev/null http://127.0.0.1:$PORT/latest.json && break; sleep 0.1; done

fail() { echo "update game test: $*" >&2; exit 1; }
run() {
    (cd $T/app && HOME=$PWD NETHACKDIR=$PWD SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy TRIMHACK_WINDOWED=1 \
        TRIMHACK_UPDATE=1 TRIMHACK_UPDATE_API=http://127.0.0.1:$PORT/latest.json TRIMHACK_SCRIPT=$1 \
        timeout 60 ./trimhack > $2 2>&1) && rc=0 || rc=$?
    echo $rc
}

# 1: from the slot screen
echo "A wait:1500 shot:$PWD/$T/slots S S S S S A A wait:4000" > $T/s1.txt
rc=$(run $PWD/$T/s1.txt $PWD/$T/log1.txt)
cat $T/log1.txt
test "$rc" = 75 || fail "the slot screen's update didn't exit 75 (it exited $rc)"
test "$(cat $T/app/VERSION)" = 9.9.9 || fail "the release wasn't installed"
echo "update game test: the slot screen offered v9.9.9, installed it and exited 75"

# 2: in a game: start one in slot 1, then START > Check for updates
echo 0.0.1 > $T/app/VERSION
echo "A A START A A A wait:300 k:n wait:300 START S S S S S S S S S S S S S S A wait:1500 A wait:4000" > $T/s2.txt
rc=$(run $PWD/$T/s2.txt $PWD/$T/log2.txt)
cat $T/log2.txt
test "$rc" = 75 || fail "the game menu's update didn't exit 75 (it exited $rc)"
test -f $T/app/save/slot1 || fail "the game wasn't saved before the restart"
test "$(cat $T/app/VERSION)" = 9.9.9 || fail "the release wasn't installed from the game menu"
echo "update game test: in a game, the update saved slot 1, installed v9.9.9 and exited 75"
