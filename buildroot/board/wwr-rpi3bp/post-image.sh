#!/usr/bin/env bash
set -euo pipefail

if [ -x "board/raspberrypi3-64/post-image.sh" ]; then
    exec "board/raspberrypi3-64/post-image.sh" "$@"
else
    exec "board/raspberrypi/post-image.sh" "$@"
fi
