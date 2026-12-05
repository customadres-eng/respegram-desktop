#!/bin/sh
# RESPEGRAM_API_ID and RESPEGRAM_API_HASH are read by the binary itself,
# RESPEGRAM_LOCAL=1 enables --local (the same environment interface the
# canary publish job uses).
set -e
exec /usr/local/bin/respegram-bot-api \
	--http-port=8081 \
	--dir=/data \
	--temp-dir=/data/temp \
	${RESPEGRAM_LOCAL:+--local} \
	"$@"
