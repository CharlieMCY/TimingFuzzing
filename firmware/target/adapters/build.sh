#!/bin/bash
# Builds the target firmware with the adapter of one driver, for the language
# model that writes the adapter (generate.sh): the environment of the repository,
# then firmware/target/build.sh <driver> head within a memory limit. It prints
# the errors and the warnings of the build.
#   firmware/target/adapters/build.sh <driver>
set -euo pipefail
repo=$(cd "$(dirname "$(realpath "$0")")/../../.." && pwd)
cd "$repo"
source ./env.sh
exec runs/tools/limited.sh 3000 firmware/target/build.sh "$1" head
