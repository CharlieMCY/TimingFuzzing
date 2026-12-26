#!/bin/bash
# Lets the language model write the adapter of each driver named:
# firmware/target/adapters/<driver>/ holds the files that it writes for the text
# of `python -m host.adapters prompt <driver>`.
#
#   CLAUDE=<the program of Claude Code> firmware/target/adapters/generate.sh <driver>...
#
# Each driver is one call of Claude Code and so one new conversation: without
# settings, MCP servers and skills, in the folder of the adapter, which is empty
# at first. The model can read and write the files of this folder and run one
# command, which builds the adapter; it corrects the files until the build has
# no errors and no warnings. The input and everything that the program reports
# of the conversation, with the model and its token counts, are kept in
# runs/adapters/.
set -euo pipefail

MODEL=claude-opus-5-5
EFFORT=max

claude=${CLAUDE:-claude}
repo=$(cd "$(dirname "$0")/../../.." && pwd)
kept=$repo/runs/adapters
mkdir -p "$kept"
cd "$repo"

for driver in "$@"; do
	folder=$repo/firmware/target/adapters/$driver
	[ ! -e "$folder" ] || { echo "$folder is there already" >&2; exit 1; }
	python -m host.adapters prompt "$driver" > "$kept/$driver.prompt.txt"
	mkdir "$folder"
	(cd "$folder" && BASH_DEFAULT_TIMEOUT_MS=1800000 BASH_MAX_TIMEOUT_MS=1800000 \
		"$claude" -p --model "$MODEL" --effort "$EFFORT" --system-prompt "" --setting-sources "" \
		--strict-mcp-config --disable-slash-commands --no-session-persistence \
		--tools "Bash,Read,Edit,Write" --permission-mode dontAsk \
		--allowedTools "Read(./**)" "Edit(./**)" "Bash($repo/firmware/target/adapters/build.sh $driver)" \
		--output-format stream-json --verbose < "$kept/$driver.prompt.txt" > "$kept/$driver.reply.jsonl")
	echo "$driver: $(ls "$folder" | tr '\n' ' ')"
done
