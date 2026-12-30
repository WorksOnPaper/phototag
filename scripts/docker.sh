#!/bin/sh
# Runs a command in Linux with all the tools, from Git Bash on Windows too:  scripts/docker.sh tests/run.sh
# Magic Lantern's sources live in the Docker volume phototag-ml and show up as ./ml: first scripts/docker.sh scripts/get-ml.sh
set -e
cd "$(dirname "$0")/.."
export MSYS_NO_PATHCONV=1
docker image inspect phototag-build > /dev/null 2>&1 || docker build -t phototag-build - < scripts/Dockerfile
exec docker run --rm -v "$(pwd -W 2>/dev/null || pwd)":/w -v phototag-ml:/w/ml phototag-build sh "$@"
