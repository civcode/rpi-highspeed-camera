#!/usr/bin/env bash
# rev2/rev3 (movable readout window; rev3 = 0x3815 0x35) staging. Preserves the installed rev1 POC
# module byte-for-byte. Never unloads the live driver, edits boot files or
# reboots; a separate explicit reboot selects the staged module.
set -euo pipefail
root=$(cd "$(dirname "$0")/../../.." && pwd)
kernel=6.18.50+rpt-rpi-2712
rev1=bc88ac19568d23a54785206b5d0aa808e4198b3be24e7b4e797ce7437b35af93
# Optional second argument: path of a rebuilt rev2 module.
candidate="${2:-$root/kernel/work/ov5647-poc-rev2-module/ov5647.ko}"
installed="/lib/modules/$kernel/updates/hscam/ov5647.ko"
backup=/var/lib/hscam-poc/ov5647-poc-rev1.ko
record=/var/lib/hscam-poc/ov5647-poc-rev2.sha256
hash() { sha256sum "$1" | awk '{print $1}'; }
[[ $(uname -r) == "$kernel" ]]
[[ $EUID == 0 ]]

check_candidate() {
 [[ $(modinfo -F name "$candidate") == ov5647 ]]
 case $(modinfo -F hscam_experimental "$candidate") in
  ov5647-poc-128-64-32-rev2-window-offset-unvalidated|ov5647-poc-128-64-32-rev3-bayer-0x35-unvalidated) ;;
  *) false;;
 esac
 [[ $(modinfo -F vermagic "$candidate") == "$kernel "* ]]
}

install_candidate() {
 # $1: module to fall back to if the resolver does not pick the new file.
 install -m644 "$candidate" "$installed.rev2-tmp"
 mv "$installed.rev2-tmp" "$installed"
 if ! depmod -a "$kernel" || [[ $(modinfo -n ov5647) != "$installed" ]]; then
   install -m644 "$1" "$installed"; depmod -a "$kernel"; exit 1
 fi
 hash "$candidate" > "$record"
}

case ${1:-status} in
stage)
 # First rev2 install over the tested rev1 POC module.
 [[ $(hash "$installed") == "$rev1" ]]
 [[ ! -e "$backup" && ! -e "$record" ]]
 check_candidate
 install -d /var/lib/hscam-poc
 install -m644 "$installed" "$backup"
 cmp "$backup" "$installed"
 install_candidate "$backup"
 echo 'rev2 staged; rev1 preserved. Reboot separately.'
 ;;
restage)
 # Replace a staged rev2 build with a newer rev2 build.
 [[ $(hash "$installed") == "$(cat "$record")" ]]
 [[ $(hash "$backup") == "$rev1" ]]
 check_candidate
 previous=$(mktemp /var/lib/hscam-poc/ov5647-rev2-previous.XXXXXX)
 install -m644 "$installed" "$previous"
 install_candidate "$previous"
 rm -f "$previous"
 echo 'rev2 rebuild staged. Reboot separately.'
 ;;
restore)
 [[ $(hash "$installed") == "$(cat "$record")" ]]
 [[ $(hash "$backup") == "$rev1" ]]
 install -m644 "$backup" "$installed.rev2-tmp"
 mv "$installed.rev2-tmp" "$installed"
 depmod -a "$kernel"
 rm -f "$record"
 mv "$backup" "$backup.restored-$(date +%Y%m%dT%H%M%S)"
 echo 'rev1 POC module restored on disk; reboot separately.'
 ;;
status)
 modinfo -n ov5647
 modinfo -F hscam_experimental "$installed" || true
 sha256sum "$installed"
 test ! -e "$backup" || sha256sum "$backup"
 test ! -e "$record" || echo "recorded rev2: $(cat "$record")"
 ;;
*) echo 'usage: manage-rev2.sh stage|restage [MODULE.ko] | restore | status' >&2; exit 2;;
esac
