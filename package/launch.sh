#!/bin/sh
# Trimhack's launcher, run by MustardOS through mux_launch.sh.
APP=trimhack
cd "$(dirname "$0")" || exit 1

# NetHack keeps everything in this folder: data, saves, scores, options
export NETHACKDIR="$PWD"
export HOME="$PWD"            # .nethackrc (NetHack's options) is here
# MustardOS's SETUP_APP has already put its own SDL2 first
export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:/usr/lib"

# Optional (remove the # to use):
# export TRIMHACK_JOYMAP=A=5,B=4   # other button numbers (see README.txt)
# export TRIMHACK_SOUND=0          # no sound at all
# export TRIMHACK_BUFFER=2048      # a bigger sound buffer if it crackles (1024)
# export TRIMHACK_UPDATE=0         # never check GitHub for a new version (an update replaces
#                                  #   this file: set it again after)

mkdir -p save dumplog
# NetHack's options: yours are kept when Trimhack is updated
[ -f .nethackrc ] || cp nethackrc.default .nethackrc
for f in perm record logfile xlogfile; do
    [ -f "$f" ] || : > "$f"
done

# exit status 75: the game has just updated itself, so start the new version
while :; do
    ./"$APP" > log.txt 2>&1
    [ $? -eq 75 ] || break
done
sync
