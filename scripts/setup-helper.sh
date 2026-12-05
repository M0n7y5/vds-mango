#!/bin/sh
# SPDX-License-Identifier: MIT
# Root half of the vds-mango setup wizard. pkexec starts it with the polkit
# action io.github.m0n7y5.vds-mango.setup.

set -eu

# Prints none, delete or edit for the drop-in given as $1. Upstream vds
# disables BlueZ's input plugin with --noplugin=input on bluetoothd's
# ExecStart. A file that holds only that line (plus [Service], an empty
# ExecStart=, blank lines and comments) can go. Any other file keeps its
# other settings, and mode=rewrite prints it without the flag.
bt_awk='
	function trim(s) {
		sub(/^[ \t]+/, "", s)
		sub(/[ \t]+$/, "", s)
		return s
	}
	function strip(line,    out, head, tok, items, n, i, kept, hit) {
		out = ""
		while (match(line, /--noplugin=[^ \t]*/)) {
			head = substr(line, 1, RSTART - 1)
			tok = substr(line, RSTART + 11, RLENGTH - 11)
			line = substr(line, RSTART + RLENGTH)
			n = split(tok, items, ",")
			kept = ""
			hit = 0
			for (i = 1; i <= n; i++) {
				if (items[i] == "input") {
					hit = 1
				} else {
					kept = kept (kept == "" ? "" : ",") items[i]
				}
			}
			if (!hit) {
				out = out head "--noplugin=" tok
			} else if (kept != "") {
				out = out head "--noplugin=" kept
				line_changed = 1
			} else {
				sub(/[ \t]+$/, "", head)
				out = out head
				line_changed = 1
			}
		}
		return out line
	}
	{
		t = trim($0)
		if (t == "" || t ~ /^[#;]/ || t == "[Service]" || t == "ExecStart=") {
			if (mode == "rewrite") print
			next
		}
		if (t ~ /^ExecStart=/ && t ~ /bluetoothd/) {
			exec_lines++
			line_changed = 0
			fixed = strip($0)
			if (line_changed) {
				hits++
				rest = fixed
				sub(/^[ \t]*ExecStart=/, "", rest)
				if (trim(rest) ~ /[ \t]/) {
					extra = 1
				}
			}
			if (mode == "rewrite") print fixed
			next
		}
		other = 1
		if (mode == "rewrite") print
	}
	END {
		if (mode != "verdict") exit
		if (hits == 0) print "none"
		else if (!other && exec_lines == 1 && !extra) print "delete"
		else print "edit"
	}
'

restore_bluetooth_input() {
	dropin_dir=$1
	changed=0
	for file in "$dropin_dir"/*.conf; do
		[ -f "$file" ] && [ ! -L "$file" ] || continue
		verdict=$(awk -v mode=verdict "$bt_awk" "$file")
		case $verdict in
		delete)
			rm -f -- "$file"
			changed=1
			;;
		edit)
			scratch=$(mktemp)
			awk -v mode=rewrite "$bt_awk" "$file" >"$scratch"
			cat "$scratch" >"$file"
			rm -f -- "$scratch"
			changed=1
			;;
		esac
	done
	if [ "$changed" -eq 0 ]; then
		echo "no bluetooth.service drop-in in $dropin_dir turns off" \
			"the input plugin" >&2
		return 1
	fi
	rmdir "$dropin_dir" 2>/dev/null || true
}

if [ "$#" -eq 0 ]; then
	echo "usage: setup-helper.sh start-service|restore-bluetooth-input" >&2
	exit 2
fi

for action in "$@"; do
	case "$action" in
	start-service)
		# A unit that failed too often refuses to start until it is reset.
		systemctl reset-failed vdsd.service 2>/dev/null || true
		systemctl enable --now vdsd.service
		;;
	restore-bluetooth-input)
		restore_bluetooth_input /etc/systemd/system/bluetooth.service.d
		systemctl daemon-reload
		systemctl restart bluetooth.service
		;;
	*)
		echo "unknown action: $action" >&2
		exit 2
		;;
	esac
done
