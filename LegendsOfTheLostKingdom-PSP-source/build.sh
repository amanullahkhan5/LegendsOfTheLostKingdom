#!/bin/sh
# Build on any PC with Docker installed (Windows/macOS/Linux):
#   sh build.sh
# Output goes to dist/.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/src -w /src pspdev/pspdev:latest \
  sh -c "apk add --no-cache xorriso python3 >/dev/null && make clean && make && sh tools/build_iso.sh"
