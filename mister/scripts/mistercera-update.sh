#!/bin/bash
# mistercera-update.sh URL SHA256 BYTES: this frontend updated in place from a release ZIP, for ES's Menu > Updates &
# downloads > Update Mistercera FE (which found the release, its ZIP's address, SHA-256 and size on GitHub).
# mistercera-update.sh latest: GitHub's answer for the latest release (its JSON on stdout), for ES to read.
#
# Both with HTTPS checked against the certificates the MiSTer has: the MiSTer downloader's (kept up to date by
# update_all), else the system's; the MiSTer's curl has none by default (it looks for another file).
#
# The ZIP is downloaded to cache/update on the SD card (never /tmp: that is the MiSTer's memory), its SHA-256
# checked, extracted beside it, and each file moved into place by renaming: a program or script that is running
# keeps its old file until it ends, and a file is never half written. As a manual update, extracting the ZIP at
# the root of the SD card: the ZIP's folder that has es-mister.sh is this folder, whatever its name; its Scripts
# folder goes beside this folder (the launcher) only when this folder has the name it has in the ZIP.
# es-mister.user.ini, ES's own settings, the covers and the caches stay (the ZIP has none of them);
# es-mister.ini is replaced, as by a manual update.
#
# Tells ES on stdout: "PROGRESS BYTES" while downloading, "STEP INSTALLING", "INSTALL PERCENT" while installing,
# "DONE" at the end.
# Exit: 0 installed, 2 arguments, 3 not enough room on the SD card, 4 download (or no certificates), 5 size or SHA-256 not the
# release's, 6 the ZIP not read or not a Mistercera FE ZIP, 7 a file not moved into place. Until the files
# are moved (exit 0 or 7) nothing of the installed frontend changes. Logged in logs/update.log.
set -u
ES=$(cd "$(dirname "$0")" && pwd)
PARENT=$(dirname "$ES")
WORK=$ES/cache/update
LOG=$ES/logs/update.log
URL=${1:-}
SHA=${2:-}
BYTES=${3:-}

mkdir -p "$ES/logs"
exec 2>>"$LOG"
log() { echo "$(date '+%F %T') $*" >>"$LOG"; }
fail() {
	log "failed ($1): $2"
	rm -rf "$WORK"
	exit "$1"
}

CA=""
for file in /media/fat/Scripts/.config/downloader/cacert.pem /etc/ssl/certs/cacert.pem /etc/ssl/certs/ca-certificates.crt /etc/ssl/cert.pem; do
	if [ -s "$file" ]; then
		CA=$file
		break
	fi
done

if [ "$URL" = latest ]; then
	[ -n "$CA" ] || { log "latest: no certificates for HTTPS"; exit 4; }
	curl -L --fail --silent --show-error --cacert "$CA" --connect-timeout 15 --max-time 60 -A Mistercera-FE \
		-H "Accept: application/vnd.github+json" https://api.github.com/repos/MisterTemaki/es-mister/releases/latest ||
		{ log "latest: GitHub did not answer"; exit 4; }
	exit 0
fi

log "== update from $URL ($BYTES bytes, SHA-256 $SHA)"
case "$URL" in
https://github.com/MisterTemaki/es-mister/releases/download/*.zip) ;;
*) fail 2 "not a Mistercera FE release ZIP's address" ;;
esac
[ -n "$CA" ] || fail 4 "no certificates for HTTPS"
[[ "$SHA" =~ ^[0-9a-f]{64}$ ]] || fail 2 "not a SHA-256"
[[ "$BYTES" =~ ^[0-9]+$ ]] || fail 2 "not a size"

# room for the ZIP, what it holds (about 1.6 times it) and a margin
rm -rf "$WORK"
mkdir -p "$WORK" || fail 3 "no $WORK"
free_kb=$(df -Pk "$ES" | awk 'NR == 2 { print $4 }')
need_kb=$((BYTES * 3 / 1024 + 51200))
[ "${free_kb:-0}" -ge "$need_kb" ] || fail 3 "${free_kb} KB free, ${need_kb} KB needed"

# the download, its size told every half second
curl -L --fail --silent --show-error --cacert "$CA" --connect-timeout 15 --max-time 1800 -o "$WORK/update.zip" "$URL" 2>>"$LOG" &
pid=$!
while kill -0 "$pid" 2>/dev/null; do
	echo "PROGRESS $(stat -c %s "$WORK/update.zip" 2>/dev/null || echo 0)"
	sleep 0.5
done
wait "$pid" || fail 4 "the download failed"
got=$(stat -c %s "$WORK/update.zip" 2>/dev/null || echo 0)
echo "PROGRESS $got"
[ "$got" = "$BYTES" ] || fail 5 "$got bytes, not $BYTES"
sum=$(sha256sum "$WORK/update.zip" | cut -d' ' -f1)
[ "$sum" = "$SHA" ] || fail 5 "SHA-256 $sum, not $SHA"
log "downloaded and checked"

echo "STEP INSTALLING"
# extracting is most of the installing (the SD card writes every file): 0-85%, by the files extracted of those
# the ZIP lists ("N files" on its listing's last line, Info-ZIP's unzip as BusyBox's); moving them 85-97%
mkdir -p "$WORK/new"
total=$(unzip -l "$WORK/update.zip" 2>>"$LOG" | awk 'END { print $(NF - 1) }')
[[ "$total" =~ ^[1-9][0-9]*$ ]] || total=0
unzip -o "$WORK/update.zip" -d "$WORK/new" 2>>"$LOG" | {
	count=0
	shown=-1
	while IFS= read -r line; do
		case "$line" in
		*inflating:* | *extracting:*)
			count=$((count + 1))
			if [ "$total" -gt 0 ]; then
				percent=$((count * 85 / total))
				[ "$percent" -gt 85 ] && percent=85
				if [ "$percent" != "$shown" ]; then
					echo "INSTALL $percent"
					shown=$percent
				fi
			fi
			;;
		esac
	done
}
[ "${PIPESTATUS[0]}" = 0 ] || fail 6 "the ZIP could not be read"
rm -f "$WORK/update.zip"
# the ZIP's frontend folder: the one with es-mister.sh and the program
src=""
for dir in "$WORK/new"/*/; do
	if [ -f "$dir/es-mister.sh" ] && [ -f "$dir/emulationstation" ]; then
		src=${dir%/}
		break
	fi
done
[ -n "$src" ] || fail 6 "no Mistercera FE folder in the ZIP"
version=$(cat "$src/version.info" 2>/dev/null)

# each file into place by renaming (same card: the old file stays for whoever has it open)
files=$(find "$WORK/new" ! -type d | wc -l)
in_src=$(find "$src" ! -type d | wc -l)
move_all() {
	local from=$1 to=$2 file
	(cd "$from" && find . -type d) | while IFS= read -r file; do
		mkdir -p "$to/$file" || exit 1
	done || return 1
	# (the count goes on from the files already moved: $3)
	(cd "$from" && find . ! -type d) | {
		count=$3
		while IFS= read -r file; do
			mv -f "$from/$file" "$to/$file" || exit 1
			count=$((count + 1))
			[ $((count % 50)) = 0 ] && [ "$files" -gt 0 ] && echo "INSTALL $((85 + count * 12 / files))"
		done
		exit 0
	}
}
move_all "$src" "$ES" 0 || fail 7 "a file could not be moved into $ES"
if [ "$(basename "$src")" = "$(basename "$ES")" ] && [ -d "$WORK/new/Scripts" ]; then
	move_all "$WORK/new/Scripts" "$PARENT/Scripts" "$in_src" || fail 7 "the launcher could not be moved into $PARENT/Scripts"
fi
echo "INSTALL 97"
rm -rf "$WORK"
sync
echo "INSTALL 100"
log "installed: $version"
echo "DONE"
exit 0
