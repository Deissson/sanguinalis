#!/bin/sh
# kernel/*.blood -> LLVM IR (blood) -> size-optimised kernel object (opt/llc) -> build/kernel.elf (lld)
set -eu
. "$(dirname "$0")/env.sh"
O=$R/build
mkdir -p "$O"
cd "$R/kernel"
blood check
blood build kernel.main --emit ir -o "$O/ir" >"$O/ir.log" || { cat "$O/ir.log"; exit 1; }
# Everything but the hosted entry and runtime shards; then drop what the three entry points can't reach.
# Function attributes in the IR pin the CPU to x86-64-v3 and add stack probes: undo both.
# Trap calls carry a source-site record; nulling it lets identical trap calls merge and drops the records.
for f in "$O"/ir/[0-9]*.ll; do
	case $f in *-entry.ll | *-rt.ll) ;; *) sed -E 's/ "target-cpu"="[^"]*"| "probe-stack"="[^"]*"| "stack-probe-size"="[^"]*"| "frame-pointer"="[^"]*"//g;s/ align 64 #0/ #0/;s/^attributes #0 = \{/& optsize minsize/;s/(call void @__blood_trap_[a-z_]+\()ptr @[^,)]*/\1ptr null/' "$f" >"$f.k" ;; esac
done
llvm-link "$O"/ir/*.ll.k -o "$O/all.bc" 2>&1 | grep -v 'Linking two modules of different' || :
opt -passes='internalize,globaldce,default<Oz>,globaldce' -internalize-public-api-list=kboot,ktrap,kpanic "$O/all.bc" -o "$O/kernel.bc"
llc -O2 -filetype=obj -relocation-model=static -code-model=kernel -function-sections -data-sections \
	-mattr=-mmx,-sse,-sse2,-avx,-x87,+soft-float "$O/kernel.bc" -o "$O/kernel.o"
clang -c -nostdinc boot.S -o "$O/boot.o"
# Every blood trap reports through one stub.
traps=$(llvm-nm -u "$O/kernel.o" | awk '/__blood_trap/{printf " --defsym=%s=blood_trap", $2}')
# shellcheck disable=SC2086
ld.lld -T link.ld --gc-sections --icf=all --build-id=none -z max-page-size=4096 -Map="$O/kernel.map" $traps \
	"$O/boot.o" "$O/kernel.o" -o "$O/kernel.sym.elf"
llvm-strip -s "$O/kernel.sym.elf" -o "$O/kernel.elf"
llvm-size "$O/kernel.elf"
echo "kernel.elf $(stat -c %s "$O/kernel.elf") bytes"
