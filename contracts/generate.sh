#!/bin/bash
# Lets the language model write the contract of each driver named, by default of
# every driver: contracts/<driver>.json is its answer to the text of
# `python -m host.contracts prompt <driver>`.
#
#   CLAUDE=<the program of Claude Code> contracts/generate.sh [driver...]
#
# Each driver is one call of Claude Code and so one new conversation: without
# tools, settings, MCP servers and skills, from an empty folder. The input and
# the whole reply of the program, with the model and its token counts, are kept
# in runs/contracts/.
set -euo pipefail

MODEL=claude-opus-5-6
EFFORT=max

claude=${CLAUDE:-claude}
repo=$(cd "$(dirname "$0")/.." && pwd)
kept=$repo/runs/contracts
empty=$(mktemp -d)
mkdir -p "$kept"
cd "$repo"
if [ $# -gt 0 ]; then
	drivers=("$@")
else
	mapfile -t drivers < <(python -c "from host.contracts import DRIVERS; print('\n'.join(DRIVERS))")
fi

"$claude" --version > "$kept/version.txt"
for driver in "${drivers[@]}"; do
	python -m host.contracts prompt "$driver" > "$kept/$driver.prompt.txt"
	(cd "$empty" && "$claude" -p --model "$MODEL" --effort "$EFFORT" --tools "" --system-prompt "" \
		--setting-sources "" --strict-mcp-config --disable-slash-commands --no-session-persistence \
		--output-format json < "$kept/$driver.prompt.txt" > "$kept/$driver.reply.json")
	python - "$kept/$driver.reply.json" "contracts/$driver.json" <<-'END'
		import json, sys
		reply = json.load(open(sys.argv[1]))
		assert not reply["is_error"], reply
		open(sys.argv[2], "w").write(reply["result"].strip() + "\n")
	END
	echo "$driver: written"
done
