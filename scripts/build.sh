#!/bin/sh
# kernel/*.blood -> LLVM IR (blood) -> size-optimised kernel object (opt/llc) -> build/kernel.elf (lld)
set -eu
. "$(dirname "$0")/env.sh"
O=$K
mkdir -p "$O"
"$R/scripts/config.sh" "$O/kernel"
cd "$O/kernel"
blood check
blood build kernel.main --emit ir -o "$O/ir" >"$O/ir.log" || { cat "$O/ir.log"; exit 1; }
# Take the shards this export lists (stale ones may linger), minus the hosted entry and runtime.
# Function attributes in the IR pin the CPU to x86-64-v3, over-align and add stack probes: undo that.
# Trap calls carry a source-site record; nulling it lets identical trap calls merge and drops the records,
# as does deleting the contract "blame" report made just before a trap. Every check itself stays.
set --
for f in $(sed -n 's/^\([0-9]*-[^ ]*\.ll\) [0-9].*/\1/p' "$O/ir/MANIFEST.txt" | grep -vE -- '-(entry|rt)\.ll$'); do
	sed -E 's/ "(target-cpu|probe-stack|stack-probe-size|frame-pointer)"="[^"]*"//g
		s/ align 64 #0/ #0/
		s/^attributes #0 = \{/& optsize minsize/
		/^ *call void @__blood_blame\(/d
		s/(call void @__blood_trap_[a-z_]+\()ptr @[^,)]*/\1ptr null/' "$O/ir/$f" >"$O/ir/$f.k"
	set -- "$@" "$O/ir/$f.k"
done
llvm-link --suppress-warnings "$@" -o "$O/all.bc"
opt -passes='internalize,globaldce,default<Oz>,globaldce' -internalize-public-api-list=kboot,ktrap,kpanic "$O/all.bc" -o "$O/kernel.bc"
llc -O2 -filetype=obj --stack-size-section -relocation-model=static -code-model=kernel -function-sections -data-sections \
	-mattr=-mmx,-sse,-sse2,-avx,-x87,+soft-float "$O/kernel.bc" -o "$O/kernel.o"
# The kernel has one 32 KiB stack: refuse any frame over 6 KiB (a table copied by value, usually).
llvm-readobj --stack-sizes "$O/kernel.o" 2>/dev/null | awk '/Functions:/{f=$2} /^ *Size:/{s=$2; sub("0x","",s); if (length(s) > 4 || (length(s) == 4 && s >= "1800")) {print "stack frame too big: " f " " $2; bad=1}} END{exit bad}' >&2
clang -c -nostdinc boot.S -o "$O/boot.o"
# Every blood trap reports through one stub.
traps=$(llvm-nm -u "$O/kernel.o" | awk '/__blood_trap/{printf " --defsym=%s=blood_trap", $2}')
# shellcheck disable=SC2086
ld.lld -T link.ld --gc-sections --icf=all --build-id=none -z max-page-size=4096 -Map="$O/kernel.map" $traps \
	"$O/boot.o" "$O/kernel.o" -o "$O/kernel.sym.elf"
llvm-strip -s "$O/kernel.sym.elf" -o "$O/kernel.elf"
llvm-size "$O/kernel.elf"
echo "kernel.elf $(stat -c %s "$O/kernel.elf") bytes"
# The compat flag must be all or nothing: no FreeBSD code or strings in a native kernel. Inlining hides names,
# so also look at what is reachable before the inliner runs.
opt -passes='internalize,function(sroa,sccp,simplifycfg),globaldce' -internalize-public-api-list=kboot,ktrap,kpanic "$O/all.bc" -o "$O/reach.bc"
n=$({ llvm-nm "$O/reach.bc"; llvm-nm "$O/kernel.sym.elf"; } | grep -ci fbsd || :)
if [ "${SANGUINALIS_COMPAT_FREEBSD:-0}" = 1 ]; then [ "$n" -gt 0 ]; else [ "$n" -eq 0 ] && ! grep -qa FreeBSD "$O/kernel.elf"; fi ||
	{ echo "FreeBSD symbol gate failed: $n symbols" >&2; exit 1; }
echo "FreeBSD compat symbols: $n"
